// interrupteurs.cpp - un interrupteur sur chaque poste lourd, pour diagnostiquer en une execution.
//
// La scene (un sol, un mur, une table, trois objets) est rendue en stereo par NKRenderer en
// DirectX 11, sans fenetre. La session est celle du simulateur du module NKXR : c'est elle qui
// dit quelle taille d'image elle recommande par oeil. Le programme ne code AUCUNE resolution en
// dur : il multiplie la taille recommandee par une echelle (en milliemes).
//
// Les interrupteurs se donnent a l'execution, sans recompiler :
//   --sans-ombres      coupe les ombres du soleil (la passe d'ombre n'est plus executee)
//   --sans-post        coupe tout le post-traitement (occultation, bloom, anticrenelage, tonemap)
//   --sans-occlusion   coupe seulement l'occultation ambiante (le reste du post-traitement reste)
//
// Usage :
//   interrupteurs capturer <image.png> [--echelle N] [--lacet DEGRES] [interrupteurs]
//       rend la scene et ecrit une capture : les deux yeux cote a cote, et sous eux une loupe
//       (x4) sur le pied du mur de l'oeil gauche. La pose est fixe : deux captures faites avec
//       les memes options, a un interrupteur pres, montrent exactement la meme vue.
//   interrupteurs mesurer <echelle> [--cadence N] [interrupteurs]
//       rend 20 trames d'echauffement puis 120 trames mesurees, a cadence imposee (6 images par
//       seconde par defaut : sur cette machine, la scene complete demande environ 122 ms de GPU
//       a l'echelle 1000, donc rien de plus rapide ne tiendrait), et ecrit UNE ligne au format
//       de mesures.txt : echelle, pixels par oeil, gpu, cpu (medianes en microsecondes), cadence
//       (centiemes d'images par seconde). Les messages vont sur la sortie d'erreur.
//   interrupteurs formule <mesures.txt>
//       ajuste temps = fixe + pente * pixels / 1000000 sur les lignes de mesures.txt (moindres
//       carres) et predit le temps a l'echelle 600
//   interrupteurs comparer <a.png> <b.png>
//       compte les points differents de deux captures
//   interrupteurs taches <capture.png>
//       luminance moyenne et luminance la plus sombre au pied du mur de l'oeil gauche (un mur
//       uni donne deux nombres presque egaux, une tache sombre abaisse le second)
//
// Le temps GPU est celui des requetes de minutage de Direct3D 11 (D3D11_QUERY_TIMESTAMP et
// TIMESTAMP_DISJOINT), posees sur le contexte natif du peripherique du moteur autour des deux
// rendus d'une trame. Les statistiques internes du moteur (GetStats) restent a zero ici : on ne
// s'en sert pas. Le temps CPU est le temps passe par le fil principal dans la trame, hors
// attente de la prochaine echeance.

#define NOMINMAX
#include "NKXR/NKXR.h"

#include "NKRHI/Core/NkDeviceFactory.h"
#include "NKRHI/Core/NkGraphicsApi.h"
#include "NKRenderer/NkRenderer.h"
#include "NKRenderer/Core/NkCamera.h"
#include "NKRenderer/Core/NkRenderGraph.h"
#include "NKRenderer/Core/NkTextureLibrary.h"
#include "NKRenderer/Materials/NkMaterialCollection.h"
#include "NKRenderer/Mesh/NkMeshSystem.h"
#include "NKRenderer/Tools/Offscreen/NkOffscreenTarget.h"
#include "NKRenderer/Tools/Render3D/NkRender3D.h"
#include "NKImage/Core/NkImage.h"

#include "NKMath/NkAngle.h"
#include "NKMath/NkMat.h"

#include <d3d11.h>
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;
using namespace nkentseu::xr;

namespace {

const int kEchauffement = 20;   // trames rendues avant de mesurer (compilation des shaders)
const int kMesurees = 120;      // trames mesurees : au moins cent
const uint32 kBandeau = 60;

// Les interrupteurs, lus sur la ligne de commande.
struct Reglages {
    bool ombres = true;
    bool post = true;
    bool occlusion = true;
    int echelle = 1000;    // milliemes de la taille recommandee par le systeme
    int cadence = 6;       // images par seconde imposees a la boucle (voir MESURER)
    float lacet = 0.0f;    // direction du regard, en degres
};

double MaintenantUs() {
    using namespace std::chrono;
    return double(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count()) / 1e3;
}

// Attend l'echeance : on dort tant qu'il reste plus de deux millisecondes, puis on tourne.
void AttendJusque(double echeanceUs) {
    for (;;) {
        const double reste = echeanceUs - MaintenantUs();
        if (reste <= 0.0) return;
        if (reste > 2000.0) Sleep(1);
    }
}

double Mediane(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

// ================================================================================================
// LA SESSION : le simulateur du module NKXR. Elle donne la taille recommandee et les deux vues.
// ================================================================================================

NkXrSession *OuvreLaSession(float lacetDegres = 0.0f) {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;   // la meme pose a chaque execution : captures comparables
    desc.simulator.yawDegrees = lacetDegres;
    desc.simulator.pitchDegrees = -22.0f;
    desc.simulator.position = math::NkVec3f(0.0f, 1.55f, 1.55f);
    NkXrSession *session = NkXrSession::Create(desc);
    if (session == nullptr) return nullptr;
    const NkXrTime limite = NkXrSession::Now() + 2000000000;
    NkXrEvent evenement;
    while (NkXrSession::Now() < limite) {
        while (session->PollEvent(evenement)) {
        }
        if (session->GetState() == NkXrSessionState::NK_XR_STATE_READY) {
            if (session->Begin()) {
                while (session->PollEvent(evenement)) {
                }
                return session;
            }
            break;
        }
    }
    NkXrSession::Destroy(session);
    return nullptr;
}

// ================================================================================================
// LE RENDU : un peripherique DirectX 11, un renderer de base (file de commandes et cible) et un
// renderer de scene. Les interrupteurs agissent ICI, a la creation, et dans DessineLaScene.
// ================================================================================================

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;
    NkRenderer *scene = nullptr;
    NkOffscreenTarget *cible = nullptr;
    uint32 largeur = 0;
    uint32 hauteur = 0;
    // Requetes de minutage du contexte natif : un anneau de trois jeux pour ne jamais attendre.
    static const int kAnneau = 3;
    ID3D11DeviceContext *ctx = nullptr;
    ID3D11Query *disjoint[kAnneau] = {};
    ID3D11Query *debut[kAnneau] = {};
    ID3D11Query *fin[kAnneau] = {};
    bool minuteurOk = false;
};

bool OuvreLeRendu(Rendu &r, uint32 largeur, uint32 hauteur, const Reglages &g) {
    r.largeur = largeur;
    r.hauteur = hauteur;
    NkDeviceInitInfo init{};
    init.api = NkGraphicsApi::NK_GFX_API_DX11;
    init.width = largeur;
    init.height = hauteur;
    r.device = NkDeviceFactory::CreateForApi(init.api, init);
    if (r.device == nullptr) return false;
    r.base = NkRenderer::Create(r.device, NkRendererConfig::For2D(init.api, largeur, hauteur));
    if (r.base == nullptr || !r.base->Initialize()) return false;
    NkOffscreenDesc od;
    od.width = largeur;
    od.height = hauteur;
    od.hasDepth = true;
    od.hdr = false;
    od.colorFmt = NkGPUFormat::NK_RGBA8_UNORM;
    od.readable = true;
    od.readback = true;
    od.name = "Oeil";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;

    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, largeur, hauteur);
    cfg.Disable(NK_SS_RENDER2D);
    cfg.Disable(NK_SS_TEXT);
    cfg.Disable(NK_SS_OVERLAY);
    cfg.Enable(NK_SS_OFFSCREEN);
    if (!g.ombres) cfg.Disable(NK_SS_SHADOW);             // INTERRUPTEUR : les ombres
    if (!g.post) cfg.Disable(NK_SS_POST_PROCESS);         // INTERRUPTEUR : le post-traitement
    cfg.postProcess.ssao = g.occlusion;                   // INTERRUPTEUR : l'occultation ambiante
    std::fprintf(stderr, "[Appli] occultation ambiante : %s, %u echantillons, rayon %.2f m\n",
                 (g.post && g.occlusion) ? "active" : "coupee", cfg.postProcess.ssaoSamples,
                 double(cfg.postProcess.ssaoRadius));
    r.scene = NkRenderer::Create(r.device, cfg);
    if (r.scene == nullptr || !r.scene->Initialize()) return false;
    r.scene->SetFinalColorTarget(r.base->GetTextures()->GetRHIHandle(r.cible->GetColorResult()));

    // Les requetes de minutage, sur le contexte natif du peripherique.
    ID3D11Device *d3d = static_cast<ID3D11Device *>(r.device->GetNativeDevice());
    r.ctx = static_cast<ID3D11DeviceContext *>(r.device->GetNativeCommandQueue());
    if (d3d == nullptr || r.ctx == nullptr) return true;   // rendu possible, minutage absent
    r.minuteurOk = true;
    for (int i = 0; i < Rendu::kAnneau; ++i) {
        D3D11_QUERY_DESC qd{};
        qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
        r.minuteurOk = r.minuteurOk && SUCCEEDED(d3d->CreateQuery(&qd, &r.disjoint[i]));
        qd.Query = D3D11_QUERY_TIMESTAMP;
        r.minuteurOk = r.minuteurOk && SUCCEEDED(d3d->CreateQuery(&qd, &r.debut[i]));
        r.minuteurOk = r.minuteurOk && SUCCEEDED(d3d->CreateQuery(&qd, &r.fin[i]));
    }
    return true;
}

void FermeLeRendu(Rendu &r) {
    for (int i = 0; i < Rendu::kAnneau; ++i) {
        if (r.disjoint[i] != nullptr) r.disjoint[i]->Release();
        if (r.debut[i] != nullptr) r.debut[i]->Release();
        if (r.fin[i] != nullptr) r.fin[i]->Release();
    }
    if (r.scene != nullptr) NkRenderer::Destroy(r.scene);
    if (r.base != nullptr) NkRenderer::Destroy(r.base);
    if (r.device != nullptr) NkDeviceFactory::Destroy(r.device);
}

// Ouvre la fenetre de minutage de la trame : tout ce que le GPU fait jusqu'a la fermeture.
void OuvreMinuteur(Rendu &r, int trame) {
    if (!r.minuteurOk) return;
    const int i = trame % Rendu::kAnneau;
    r.ctx->Begin(r.disjoint[i]);
    r.ctx->End(r.debut[i]);
}

void FermeMinuteur(Rendu &r, int trame) {
    if (!r.minuteurOk) return;
    const int i = trame % Rendu::kAnneau;
    r.ctx->End(r.fin[i]);
    r.ctx->End(r.disjoint[i]);
    // Sans Flush, le pilote garde ces deux requetes dans son tampon jusqu'a la trame suivante :
    // le GPU les executerait en retard et le temps mesure inclurait l'attente entre deux trames.
    r.ctx->Flush();
}

// Lit le temps GPU (microsecondes) d'une trame fermee. Attend si le GPU n'a pas fini.
// Rend -1 si la mesure est inutilisable (horloge discontinue).
double LitLeTempsGpu(Rendu &r, int trame) {
    if (!r.minuteurOk) return -1.0;
    const int i = trame % Rendu::kAnneau;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
    UINT64 a = 0;
    UINT64 b = 0;
    while (r.ctx->GetData(r.disjoint[i], &dj, sizeof(dj), 0) != S_OK) {
        Sleep(0);
    }
    while (r.ctx->GetData(r.debut[i], &a, sizeof(a), 0) != S_OK) {
        Sleep(0);
    }
    while (r.ctx->GetData(r.fin[i], &b, sizeof(b), 0) != S_OK) {
        Sleep(0);
    }
    if (dj.Disjoint || dj.Frequency == 0 || b < a) return -1.0;
    return 1e6 * double(b - a) / double(dj.Frequency);
}

void Boite(NkRender3D *r3d, NkMeshSystem *meshes, const NkVec3f &centre, const NkVec3f &taille,
           const NkVec3f &teinte, bool ombres, float32 lacetRadians = 0.f) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) *
                   NkMat4f::RotationY(NkAngle::FromRad(lacetRadians)) * NkMat4f::Scale(taille);
    const float32 m = std::max(taille.x, std::max(taille.y, taille.z));
    dc.aabb = {{centre.x - m, centre.y - m, centre.z - m},
               {centre.x + m, centre.y + m, centre.z + m}};
    dc.castShadow = ombres;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 0.8f;
    r3d->Submit(dc);
}

// La scene vue depuis la pose d'un oeil : un sol, un mur, une table et trois objets.
void DessineLaScene(NkRenderer *renderer, NkICommandBuffer *cmd, const NkXrView &oeil,
                    bool ombres) {
    NkRender3D *r3d = renderer->GetRender3D();
    NkMeshSystem *meshes = renderer->GetMeshSystem();
    renderer->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = renderer->GetMaterialCollection()) {
        mc->Upload();
    }

    const NkVec3f avant = NkXrForward(oeil.orientation);
    NkCamera3DData cd;
    cd.position = oeil.position;
    cd.target = oeil.position + avant;
    cd.up = NkXrUp(oeil.orientation);
    cd.fovY = (oeil.fov.angleUp - oeil.fov.angleDown) * 180.f / math::NK_PI_F;
    cd.aspect = (std::tan(oeil.fov.angleRight) - std::tan(oeil.fov.angleLeft)) /
                (std::tan(oeil.fov.angleUp) - std::tan(oeil.fov.angleDown));
    cd.nearPlane = 0.05f;
    cd.farPlane = 100.f;

    NkSceneContext sctx;
    sctx.camera = NkCamera3D(cd);
    sctx.time = 0.f;
    r3d->SetIBLStrength(0.45f);
    NkLightDesc soleil;
    soleil.type = NkLightType::NK_DIRECTIONAL;
    soleil.direction = {-0.4f, -1.f, -0.5f};
    soleil.color = {1.f, 0.96f, 0.88f};
    soleil.intensity = 3.2f;
    soleil.castShadow = ombres;
    sctx.lights.PushBack(soleil);

    r3d->BeginScene(sctx);
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({12.f, 1.f, 12.f});
    sol.aabb = {{-6.f, 0.f, -6.f}, {6.f, 0.f, 6.f}};
    sol.castShadow = false;
    sol.tint = {0.42f, 0.40f, 0.37f};
    sol.metallic = 0.f;
    sol.roughness = 1.f;
    r3d->Submit(sol);
    Boite(r3d, meshes, {0.f, 1.5f, -2.2f}, {9.f, 3.f, 0.2f}, {0.56f, 0.64f, 0.78f}, ombres);
    Boite(r3d, meshes, {0.f, 0.72f, 0.f}, {1.4f, 0.08f, 0.8f}, {0.55f, 0.35f, 0.18f}, ombres);
    Boite(r3d, meshes, {-0.62f, 0.34f, 0.f}, {0.08f, 0.68f, 0.7f}, {0.40f, 0.25f, 0.13f}, ombres);
    Boite(r3d, meshes, {0.62f, 0.34f, 0.f}, {0.08f, 0.68f, 0.7f}, {0.40f, 0.25f, 0.13f}, ombres);
    Boite(r3d, meshes, {-0.35f, 0.89f, 0.05f}, {0.26f, 0.26f, 0.26f}, {0.90f, 0.18f, 0.12f},
          ombres, 0.55f);
    Boite(r3d, meshes, {0.10f, 0.96f, -0.15f}, {0.18f, 0.40f, 0.18f}, {0.18f, 0.45f, 0.95f},
          ombres, 0.25f);
    Boite(r3d, meshes, {0.42f, 0.84f, 0.18f}, {0.16f, 0.16f, 0.16f}, {0.25f, 0.80f, 0.30f},
          ombres, 0.80f);

    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

// Rend un oeil dans la cible. Relit les pixels (RGBA, de haut en bas) seulement si on en donne.
bool RendUnOeil(Rendu &r, const NkXrView &oeil, bool ombres, uint8 *pixels) {
    if (!r.base->BeginFrame()) return false;
    DessineLaScene(r.scene, r.base->GetCmd(), oeil, ombres);
    r.base->Present();
    r.base->EndFrame();
    return pixels == nullptr || r.cible->ReadbackPixels(pixels);
}

// ================================================================================================
// LA BOUCLE : attendre, commencer, localiser, rendre les deux yeux, finir.
// ================================================================================================

// Une trame stereo : la scene est la meme pour les deux yeux, seul le point de vue change.
// Si pixels est donne (deux tampons), les deux yeux sont relus.
bool UneTrame(NkXrSession &session, NkXrSwapchain *chaines[2], Rendu &rendu, const Reglages &g,
              int numero, uint8 *pixels[2]) {
    NkXrFrameState etat;
    if (!session.WaitFrame(etat) || !session.BeginFrame()) return false;
    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    NkXrLayerProjection couche;
    couche.space = NkXrSpaceType::NK_XR_SPACE_STAGE;
    NkXrView vues[NK_XR_EYE_COUNT];
    bool dessinee = etat.shouldRender && session.LocateViews(sol, etat.predictedDisplayTime, vues);
    if (dessinee) OuvreMinuteur(rendu, numero);
    for (int oeil = 0; dessinee && oeil < 2; ++oeil) {      // la boucle autour de l'oeil seulement
        uint32 index = 0;
        uint8 *tampon = (pixels != nullptr) ? pixels[oeil] : nullptr;
        dessinee = chaines[oeil]->AcquireImage(index) &&
                   RendUnOeil(rendu, vues[oeil], g.ombres, tampon);
        chaines[oeil]->ReleaseImage();
        couche.views[oeil].pose.position = vues[oeil].position;
        couche.views[oeil].pose.orientation = vues[oeil].orientation;
        couche.views[oeil].fov = vues[oeil].fov;
        couche.views[oeil].swapchain = chaines[oeil];
        couche.views[oeil].imageIndex = chaines[oeil]->GetLastReleasedIndex();
    }
    if (dessinee) FermeMinuteur(rendu, numero);
    NkXrFrameEndInfo fin;
    fin.displayTime = etat.predictedDisplayTime;
    fin.projection = dessinee ? &couche : nullptr;
    session.EndFrame(fin);   // toujours, meme sans rien a montrer
    return dessinee;
}

bool CreeLesChaines(NkXrSession &session, uint32 largeur, uint32 hauteur,
                    NkXrSwapchain *chaines[2]) {
    for (int oeil = 0; oeil < 2; ++oeil) {
        NkXrSwapchainDesc sd;
        sd.width = largeur;
        sd.height = hauteur;
        sd.imageCount = 1;
        sd.eye = static_cast<NkXrEye>(oeil);
        sd.name = oeil == 0 ? "gauche" : "droit";
        chaines[oeil] = session.CreateSwapchain(sd);
        if (chaines[oeil] == nullptr) return false;
    }
    return true;
}

void FermeLaSession(NkXrSession &session, NkXrSwapchain *chaines[2]) {
    session.RequestExit();
    NkXrEvent evenement;
    while (session.PollEvent(evenement)) {
    }
    session.End();
    for (int oeil = 0; oeil < 2; ++oeil) {
        if (chaines[oeil] != nullptr) session.DestroySwapchain(chaines[oeil]);
    }
}

// La taille de l'oeil : la taille recommandee par le systeme, multipliee par l'echelle (milliemes),
// chaque dimension tronquee separement.
void TailleDeLOeil(NkXrSession &session, int echelle, uint32 &largeur, uint32 &hauteur) {
    const NkXrSystemInfo info = session.GetSystemInfo();
    largeur = info.views[0].recommendedWidth * uint32(echelle) / 1000u;
    hauteur = info.views[0].recommendedHeight * uint32(echelle) / 1000u;
}

// ================================================================================================
// MESURER : 20 trames d'echauffement, 120 trames mesurees, a cadence imposee.
// ================================================================================================

int Mesurer(const Reglages &g) {
    NkXrSession *session = OuvreLaSession();
    if (session == nullptr) {
        std::fprintf(stderr, "[Appli] aucune session\n");
        return 1;
    }
    uint32 largeur = 0;
    uint32 hauteur = 0;
    TailleDeLOeil(*session, g.echelle, largeur, hauteur);
    Rendu rendu;
    NkXrSwapchain *chaines[2] = {nullptr, nullptr};
    if (largeur == 0 || hauteur == 0 || !OuvreLeRendu(rendu, largeur, hauteur, g) ||
        !CreeLesChaines(*session, largeur, hauteur, chaines)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    if (!rendu.minuteurOk) {
        std::fprintf(stderr, "[Appli] requetes de minutage GPU indisponibles\n");
        return 1;
    }
    std::fprintf(stderr, "[Appli] echelle %d : %u x %u par oeil, cadence imposee %d, ombres %d, "
                 "post %d, occlusion %d\n", g.echelle, largeur, hauteur, g.cadence,
                 int(g.ombres), int(g.post), int(g.occlusion));

    const double periodeUs = 1e6 / double(g.cadence);
    const int total = kEchauffement + kMesurees;
    std::vector<double> debuts;
    std::vector<double> cpu;
    std::vector<double> gpu;
    double depart = MaintenantUs() + 200000.0;
    int creneau = 0;         // le numero de l'echeance dans la grille courante
    int precedente = -1;     // la trame dont le minuteur attend d'etre lu
    int rendues = 0;
    int depassements = 0;

    for (int t = 0; t < total; ++t) {
        if (t == kEchauffement) {
            // L'echauffement (compilation des shaders) a pris du retard : on repart d'une grille
            // neuve, sinon les trames mesurees rattraperaient le retard sans attendre.
            depart = MaintenantUs() + periodeUs;
            creneau = 0;
        }
        AttendJusque(depart + double(creneau++) * periodeUs);
        if (precedente >= 0) {
            const double g1 = LitLeTempsGpu(rendu, precedente);
            if (precedente >= kEchauffement) {
                gpu.push_back(g1);
                if (g1 > periodeUs) ++depassements;
            }
        }
        const double a = MaintenantUs();
        const bool ok = UneTrame(*session, chaines, rendu, g, t, nullptr);
        const double b = MaintenantUs();
        precedente = ok ? t : -1;
        if (ok) ++rendues;
        if (t >= kEchauffement) {
            debuts.push_back(a);
            cpu.push_back(b - a);
        }
    }
    if (precedente >= 0) gpu.push_back(LitLeTempsGpu(rendu, precedente));

    // On ne garde que les mesures valides (horloge continue).
    std::vector<double> gpuBon;
    for (double v : gpu) {
        if (v >= 0.0) gpuBon.push_back(v);
    }
    const double cadence = debuts.size() > 1
        ? 1e6 * double(debuts.size() - 1) / (debuts.back() - debuts.front()) : 0.0;
    std::fprintf(stderr, "[Appli] %d trames rendues sur %d, %zu mesures gpu valides, "
                 "gpu max %.0f us, cpu max %.0f us, depassements de la periode : %d\n",
                 rendues, total, gpuBon.size(),
                 gpuBon.empty() ? 0.0 : *std::max_element(gpuBon.begin(), gpuBon.end()),
                 cpu.empty() ? 0.0 : *std::max_element(cpu.begin(), cpu.end()), depassements);

    const long long pixels = static_cast<long long>(largeur) * static_cast<long long>(hauteur);
    std::printf("echelle : %d, pixels : %lld, gpu : %lld, cpu : %lld, cadence : %lld\n", g.echelle,
                pixels, std::llround(Mediane(gpuBon)), std::llround(Mediane(cpu)),
                std::llround(cadence * 100.0));

    FermeLaSession(*session, chaines);
    FermeLeRendu(rendu);
    NkXrSession::Destroy(session);
    return 0;
}

// ================================================================================================
// CAPTURER : une trame, les deux yeux relus, un bandeau, une loupe sur le pied du mur.
// ================================================================================================

struct Lettre {
    char code;
    const char *points;
};

// Une police de 5 x 7 points : chaque caractere, ligne par ligne, de haut en bas.
const Lettre kPolice[] = {
    {'A', "01110100011000111111100011000110001"}, {'B', "11110100011000111110100011000111110"},
    {'C', "01110100011000010000100001000101110"}, {'D', "11110100011000110001100011000111110"},
    {'E', "11111100001000011110100001000011111"}, {'F', "11111100001000011110100001000010000"},
    {'G', "01110100011000010111100011000101111"}, {'H', "10001100011000111111100011000110001"},
    {'I', "01110001000010000100001000010001110"}, {'J', "00111000100001000010100101001001100"},
    {'K', "10001100101010011000101001001010001"}, {'L', "10000100001000010000100001000011111"},
    {'M', "10001110111010110101100011000110001"}, {'N', "10001110011010110011100011000110001"},
    {'O', "01110100011000110001100011000101110"}, {'P', "11110100011000111110100001000010000"},
    {'Q', "01110100011000110001101011001001101"}, {'R', "11110100011000111110101001001010001"},
    {'S', "01111100001000001110000010000111110"}, {'T', "11111001000010000100001000010000100"},
    {'U', "10001100011000110001100011000101110"}, {'V', "10001100011000110001100010101000100"},
    {'W', "10001100011000110101101011101110001"}, {'X', "10001100010101000100010101000110001"},
    {'Y', "10001100010101000100001000010000100"}, {'Z', "11111000010001000100010001000011111"},
    {'0', "01110100011001110101110011000101110"}, {'1', "00100011000010000100001000010001110"},
    {'2', "01110100010000100010001000100011111"}, {'3', "11110000010000101110000010000111110"},
    {'4', "00010001100101010010111110001000010"}, {'5', "11111100001111000001000011000101110"},
    {'6', "00110010001000011110100011000101110"}, {'7', "11111000010001000100010000100001000"},
    {'8', "01110100011000101110100011000101110"}, {'9', "01110100011000101111000010001001100"},
    {':', "00000001000010000000001000010000000"}, {',', "00000000000000000000001000010001000"},
    {'-', "00000000000000011111000000000000000"}, {'.', "00000000000000000000000000011000110"},
    {'/', "00001000010001000100010001000010000"},
};

void Ecrit(NkImage &image, int x, int y, const char *texte, int taille) {
    for (const char *c = texte; *c != '\0'; ++c, x += 6 * taille) {
        const char majuscule = (*c >= 'a' && *c <= 'z') ? static_cast<char>(*c - 32) : *c;
        for (const Lettre &l : kPolice) {
            if (l.code != majuscule) continue;
            for (int p = 0; p < 35; ++p) {
                if (l.points[p] != '1') continue;
                for (int dy = 0; dy < taille; ++dy) {
                    uint8 *rangee = image.RowPtr(y + (p / 5) * taille + dy);
                    for (int dx = 0; dx < taille; ++dx) {
                        std::memset(rangee + 4 * (x + (p % 5) * taille + dx), 255, 4);
                    }
                }
            }
        }
    }
}

bool Ecrire(const char *chemin, const Rendu &r, const uint8 *gauche, const uint8 *droit,
            const char *ligne1, const char *ligne2) {
    const uint32 l = r.largeur;
    const uint32 h = r.hauteur;
    const uint32 zoom = 4;
    const uint32 loupeH = std::max<uint32>(8u, h * 8u / 100u) * zoom;   // 8 % de la hauteur, x4
    NkImage image;
    const math::NkColor fond(20, 20, 28, 255);
    if (!image.Create(2 * l, kBandeau + h + loupeH, fond, 4)) return false;
    for (uint32 y = 0; y < h; ++y) {
        uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
        const uint32 octets = 4 * l;
        std::memcpy(rangee, gauche + y * octets, octets);
        std::memcpy(rangee + octets, droit + y * octets, octets);
        for (uint32 x = 0; x < 2 * l; ++x) rangee[4 * x + 3] = 255;
        std::memset(rangee + octets - 4, 255, 8);   // le trait entre les deux yeux
    }
    // La loupe : le pied du mur (46 % a 54 % de la hauteur) de l'oeil gauche, agrandi quatre fois.
    const uint32 y0 = h * 46u / 100u;
    const uint32 colonnes = std::min<uint32>(l, 2u * l / zoom);   // la largeur de l'image / 4
    for (uint32 y = 0; y < loupeH; ++y) {
        uint8 *rangee = image.RowPtr(static_cast<int32>(kBandeau + h + y));
        for (uint32 x = 0; x < 2 * l; ++x) {
            const uint32 sx = x / zoom;
            const uint32 sy = y0 + y / zoom;
            if (sx >= colonnes || sy >= h) continue;
            std::memcpy(rangee + 4 * x, gauche + (size_t(sy) * l + sx) * 4, 4);
            rangee[4 * x + 3] = 255;
        }
    }
    Ecrit(image, 12, 8, ligne1, 3);
    Ecrit(image, 12, 36, ligne2, 2);
    return image.SavePNG(chemin);
}

int Capturer(const char *chemin, const Reglages &g) {
    NkXrSession *session = OuvreLaSession(g.lacet);
    if (session == nullptr) {
        std::fprintf(stderr, "[Appli] aucune session\n");
        return 1;
    }
    uint32 largeur = 0;
    uint32 hauteur = 0;
    TailleDeLOeil(*session, g.echelle, largeur, hauteur);
    Rendu rendu;
    NkXrSwapchain *chaines[2] = {nullptr, nullptr};
    if (largeur == 0 || hauteur == 0 || !OuvreLeRendu(rendu, largeur, hauteur, g) ||
        !CreeLesChaines(*session, largeur, hauteur, chaines)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    std::vector<uint8> pg(size_t(largeur) * hauteur * 4);
    std::vector<uint8> pd(size_t(largeur) * hauteur * 4);
    uint8 *pixels[2] = {pg.data(), pd.data()};
    bool ecrite = false;
    for (int t = 0; t < 8; ++t) {   // les premieres trames chauffent le rendu, la derniere est lue
        const bool derniere = (t == 7);
        if (!UneTrame(*session, chaines, rendu, g, t, derniere ? pixels : nullptr)) break;
        if (!derniere) continue;
        char ligne1[128];
        char ligne2[128];
        std::snprintf(ligne1, sizeof(ligne1), "ECHELLE %d : %u X %u PAR OEIL", g.echelle, largeur,
                      hauteur);
        std::snprintf(ligne2, sizeof(ligne2),
                      "OMBRES %s, POST-TRAITEMENT %s, OCCULTATION %s, LOUPE X4 EN BAS",
                      g.ombres ? "OUI" : "NON", g.post ? "OUI" : "NON",
                      (g.post && g.occlusion) ? "OUI" : "NON");
        ecrite = Ecrire(chemin, rendu, pixels[0], pixels[1], ligne1, ligne2);
    }
    std::fprintf(stderr, "[Appli] capture %s : %s (ombres %d, post %d, occlusion %d)\n", chemin,
                 ecrite ? "ecrite" : "ECHEC", int(g.ombres), int(g.post), int(g.occlusion));
    FermeLaSession(*session, chaines);
    FermeLeRendu(rendu);
    NkXrSession::Destroy(session);
    return ecrite ? 0 : 1;
}

// ================================================================================================
// COMPARER : combien de points different dans la scene (sous le bandeau) ?
// ================================================================================================

int Comparer(const char *cheminA, const char *cheminB) {
    NkImage a;
    NkImage b;
    if (!a.Load(cheminA, 4) || !b.Load(cheminB, 4) || a.Width() != b.Width() ||
        a.Height() != b.Height()) {
        std::printf("captures illisibles ou de tailles differentes\n");
        return 1;
    }
    unsigned scene = 0;
    for (int32 y = static_cast<int32>(kBandeau); y < a.Height(); ++y) {
        const uint8 *ra = a.RowPtr(y);
        const uint8 *rb = b.RowPtr(y);
        for (int32 x = 0; x < a.Width(); ++x) {
            if (std::memcmp(ra + 4 * x, rb + 4 * x, 4) != 0) ++scene;
        }
    }
    const unsigned total = static_cast<unsigned>(a.Width()) *
                           static_cast<unsigned>(a.Height() - static_cast<int32>(kBandeau));
    std::printf("points differents : %u sur %u sous le bandeau\n", scene, total);
    return 0;
}

// ================================================================================================
// TACHES : deux chiffres pour les taches sombres du mur. Sur une zone du pied du mur de l'oeil
// gauche (de 44 % a 50 % de la hauteur, les 22 % de gauche, a gauche des objets), on donne la
// luminance moyenne et la luminance du point le plus sombre, sur 255. Un mur uni donne deux
// nombres presque egaux ; une tache sombre abaisse le second et un peu le premier.
// ================================================================================================

int Taches(const char *chemin) {
    NkImage a;
    if (!a.Load(chemin, 4)) {
        std::printf("capture illisible\n");
        return 1;
    }
    // La hauteur h d'un oeil se retrouve : hauteur de l'image = bandeau + h + loupe(h).
    int32 h = 0;
    for (int32 c = 1; c < a.Height() && h == 0; ++c) {
        const int32 loupe = std::max(8, c * 8 / 100) * 4;
        if (static_cast<int32>(kBandeau) + c + loupe == a.Height()) h = c;
    }
    if (h == 0) {
        std::printf("disposition de la capture non reconnue\n");
        return 1;
    }
    const int32 l = a.Width() / 2;
    const int32 y0 = static_cast<int32>(kBandeau) + h * 44 / 100;
    const int32 y1 = static_cast<int32>(kBandeau) + h * 50 / 100;
    const int32 x1 = l * 22 / 100;
    double somme = 0.0;
    double sombre = 255.0;
    long long n = 0;
    for (int32 y = y0; y < y1; ++y) {
        const uint8 *r = a.RowPtr(y);
        for (int32 x = 0; x < x1; ++x) {
            const uint8 *p = r + 4 * x;
            const double lum = 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
            somme += lum;
            sombre = std::min(sombre, lum);
            ++n;
        }
    }
    std::printf("pied du mur : moyenne %lld, plus sombre %lld (niveaux sur 255, %lld points, "
                "zone %d x %d)\n",
                std::llround(somme / double(n)), std::llround(sombre), n, x1, y1 - y0);
    return 0;
}

// ================================================================================================
// FORMULE : temps = fixe + pente * pixels / 1000000, ajustee aux moindres carres.
// ================================================================================================

int Formule(const char *chemin) {
    std::FILE *f = std::fopen(chemin, "r");
    if (f == nullptr) {
        std::printf("fichier illisible : %s\n", chemin);
        return 1;
    }
    std::vector<double> x;   // millions de pixels par oeil
    std::vector<double> y;   // microsecondes de GPU
    char ligne[256];
    while (std::fgets(ligne, sizeof(ligne), f) != nullptr) {
        int echelle = 0;
        long long pixels = 0;
        long long gpu = 0;
        long long cpu = 0;
        long long cadence = 0;
        const char *modele =
            "echelle : %d, pixels : %lld, gpu : %lld, cpu : %lld, cadence : %lld";
        if (std::sscanf(ligne, modele, &echelle, &pixels, &gpu, &cpu, &cadence) == 5) {
            x.push_back(double(pixels) / 1e6);
            y.push_back(double(gpu));
        }
    }
    std::fclose(f);
    if (x.size() < 3) {
        std::printf("il faut au moins trois lignes valides, trouve %zu\n", x.size());
        return 1;
    }
    double mx = 0.0;
    double my = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        mx += x[i];
        my += y[i];
    }
    mx /= double(x.size());
    my /= double(x.size());
    double sxy = 0.0;
    double sxx = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        sxy += (x[i] - mx) * (y[i] - my);
        sxx += (x[i] - mx) * (x[i] - mx);
    }
    const double pente = sxy / sxx;           // microsecondes par million de pixels par oeil
    const double fixe = my - pente * mx;      // microsecondes : le cout independant des pixels
    double pire = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        pire = std::max(pire, std::fabs(fixe + pente * x[i] - y[i]));
    }
    std::printf("points : %zu\n", x.size());
    std::printf("fixe : %.0f us\n", fixe);
    std::printf("pente : %.0f us par million de pixels et par oeil\n", pente);
    std::printf("ecart maximal de la droite aux mesures : %.0f us\n", pire);

    NkXrSession *session = OuvreLaSession();
    if (session == nullptr) {
        std::printf("aucune session : pas de taille recommandee\n");
        return 1;
    }
    uint32 largeur = 0;
    uint32 hauteur = 0;
    TailleDeLOeil(*session, 600, largeur, hauteur);
    const double pixels600 = double(largeur) * double(hauteur);
    std::printf("echelle 600 : %u x %u, pixels : %.0f\n", largeur, hauteur, pixels600);
    std::printf("gpu predit a 600 : %.0f us\n", fixe + pente * pixels600 / 1e6);
    std::printf("gpu predit a 0 pixel (le cout fixe) : %.0f us\n", fixe);
    NkXrSwapchain *aucune[2] = {nullptr, nullptr};
    FermeLaSession(*session, aucune);
    NkXrSession::Destroy(session);
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    timeBeginPeriod(1);   // un Sleep(1) dure environ une milliseconde
    _setmode(_fileno(stdout), _O_BINARY);   // des fins de ligne LF, meme redirige dans un fichier

    Reglages g;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--sans-ombres") g.ombres = false;
        else if (a == "--sans-post") g.post = false;
        else if (a == "--sans-occlusion") g.occlusion = false;
        else if (a == "--echelle" && i + 1 < argc) g.echelle = std::atoi(argv[++i]);
        else if (a == "--cadence" && i + 1 < argc) g.cadence = std::atoi(argv[++i]);
        else if (a == "--lacet" && i + 1 < argc) g.lacet = float(std::atof(argv[++i]));
    }
    if (g.echelle < 100 || g.echelle > 2000 || g.cadence < 1) {
        std::fprintf(stderr, "echelle entre 100 et 2000, cadence au moins 1\n");
        return 2;
    }
    if (argc >= 3 && std::strcmp(argv[1], "mesurer") == 0) {
        g.echelle = std::atoi(argv[2]);
        if (g.echelle < 100 || g.echelle > 2000) return 2;
        return Mesurer(g);
    }
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0) return Capturer(argv[2], g);
    if (argc >= 3 && std::strcmp(argv[1], "formule") == 0) return Formule(argv[2]);
    if (argc >= 3 && std::strcmp(argv[1], "taches") == 0) return Taches(argv[2]);
    if (argc >= 4 && std::strcmp(argv[1], "comparer") == 0) return Comparer(argv[2], argv[3]);
    std::fprintf(stderr, "usage : voir l'en-tete de interrupteurs.cpp\n");
    return 2;
}
