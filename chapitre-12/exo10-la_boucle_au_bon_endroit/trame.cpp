// trame.cpp - la boucle des deux yeux, au bon endroit.
//
// Ce qui depend du point de vue double (les pixels, la soumission des ordres). Le reste ne double
// pas : mettre a jour la scene, lire les entrees, jouer le son. La faute naturelle est d'ecrire la
// boucle des yeux AUTOUR DE TOUT. Ici, la scene contient un objet mobile : un cube jaune qui
// avance de 1000 milliemes d'unite par seconde. Avec la boucle fautive, la scene est mise a jour
// une fois par oeil : le cube va deux fois trop vite, alors que chaque image est juste.
//
// Les deux versions de la boucle sont dans UneTrame : la fautive en commentaire (lignes //F), la
// juste en code. Pour reproduire avant.txt et avant.png, on retire les "//F " de la version
// fautive et on supprime la version juste (les lignes entre DEBUT VERSION JUSTE et FIN VERSION
// JUSTE), puis on recompile. Tout le reste du programme est identique.
//
// La session est celle du simulateur du module NKXR : elle donne la taille d'image recommandee par
// oeil (le programme la multiplie par une echelle, il ne code aucune resolution en dur). Le rendu
// est fait par NKRenderer en DirectX 11, sans fenetre.
//
// Usage :
//   trame releve <fichier.txt> [--echelle N] [--cadence N]
//       20 trames, une ligne par trame : trame, gpu, cpu (microsecondes), scene, position.
//       scene est le nombre de mises a jour de la scene faites dans la trame ; position est la
//       distance parcourue par le cube, en milliemes d'unite, a la fin de la trame.
//       Le pas de temps de la simulation est la periode imposee (1000000 / cadence microsecondes).
//   trame capturer <image.png> [--echelle N] [--cadence N]
//       la troisieme trame : les deux yeux cote a cote, le cube jaune, et une dalle blanche posee
//       la ou le cube devrait etre apres trois pas de temps
//
// Le temps GPU est celui des requetes de minutage de Direct3D 11 (D3D11_QUERY_TIMESTAMP et
// TIMESTAMP_DISJOINT) posees sur le contexte natif du peripherique du moteur autour des deux rendus
// d'une trame. Le temps CPU est le temps passe par le fil principal dans la trame, hors attente de
// la prochaine echeance. La cadence est imposee : la boucle attend chaque echeance.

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

const int kEchauffement = 8;      // trames rendues avant de relever (compilation des shaders)
const int kReleves = 20;          // trames relevees
const uint32 kBandeau = 60;
const long long kVitesseMm = 1000;   // milliemes d'unite par seconde

struct Reglages {
    int echelle = 1000;    // milliemes de la taille recommandee par le systeme
    int cadence = 6;       // images par seconde imposees ; le pas de temps en decoule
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

// ================================================================================================
// LA SCENE : ce qu'on met a jour une fois par trame.
// ================================================================================================

struct EtatScene {
    long long tempsUs = 0;   // temps simule : la somme des pas de temps appliques
    int misesAJour = 0;      // appels de MettreAJourLaScene dans la trame courante
};

// Fait avancer la simulation d'un pas. Cette fonction ne depend pas de l'oeil.
void MettreAJourLaScene(EtatScene &scene, long long pasUs) {
    scene.tempsUs += pasUs;
    ++scene.misesAJour;
}

// La distance parcourue par le cube, en milliemes d'unite : vitesse * temps, on multiplie avant
// de diviser.
long long PositionMm(long long tempsUs) {
    return kVitesseMm * tempsUs / 1000000;
}

// Le cube va et vient sur 1200 milliemes : il reste dans le champ des deux yeux.
float AbscisseDuCube(long long positionMm) {
    const long long m = positionMm % 2400;
    const long long x = (m < 1200) ? (-600 + m) : (600 - (m - 1200));
    return float(x) / 1000.f;
}

// ================================================================================================
// LA SESSION : le simulateur du module NKXR. Elle donne la taille recommandee et les deux vues.
// ================================================================================================

NkXrSession *OuvreLaSession() {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;   // la meme pose a chaque execution
    desc.simulator.yawDegrees = 0.0f;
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
// LE RENDU : un peripherique DirectX 11, un renderer de base (file de commandes et cible) et un
// renderer de scene, plus les requetes de minutage du contexte natif.
// ================================================================================================

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;
    NkRenderer *scene = nullptr;
    NkOffscreenTarget *cible = nullptr;
    uint32 largeur = 0;
    uint32 hauteur = 0;
    static const int kAnneau = 3;   // trois jeux de requetes : on ne lit jamais la trame en cours
    ID3D11DeviceContext *ctx = nullptr;
    ID3D11Query *disjoint[kAnneau] = {};
    ID3D11Query *debut[kAnneau] = {};
    ID3D11Query *fin[kAnneau] = {};
    bool minuteurOk = false;
};

bool OuvreLeRendu(Rendu &r, uint32 largeur, uint32 hauteur) {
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
    r.scene = NkRenderer::Create(r.device, cfg);
    if (r.scene == nullptr || !r.scene->Initialize()) return false;
    r.scene->SetFinalColorTarget(r.base->GetTextures()->GetRHIHandle(r.cible->GetColorResult()));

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
           const NkVec3f &teinte, float32 lacetRadians = 0.f) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) *
                   NkMat4f::RotationY(NkAngle::FromRad(lacetRadians)) * NkMat4f::Scale(taille);
    const float32 m = std::max(taille.x, std::max(taille.y, taille.z));
    dc.aabb = {{centre.x - m, centre.y - m, centre.z - m},
               {centre.x + m, centre.y + m, centre.z + m}};
    dc.castShadow = true;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 0.8f;
    r3d->Submit(dc);
}

// La scene vue depuis la pose d'un oeil : un sol, un mur, une table, trois objets, et le cube
// mobile a la position courante de la simulation. Si devraitMm est positif, une dalle blanche
// marque la ou le cube devrait etre.
void DessineLaScene(NkRenderer *renderer, NkICommandBuffer *cmd, const NkXrView &oeil,
                    const EtatScene &etat, long long devraitMm) {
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
    soleil.castShadow = true;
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
    Boite(r3d, meshes, {0.f, 1.5f, -2.2f}, {9.f, 3.f, 0.2f}, {0.56f, 0.64f, 0.78f});   // le mur
    Boite(r3d, meshes, {0.f, 0.72f, 0.f}, {1.4f, 0.08f, 0.8f}, {0.55f, 0.35f, 0.18f});
    Boite(r3d, meshes, {-0.62f, 0.34f, 0.f}, {0.08f, 0.68f, 0.7f}, {0.40f, 0.25f, 0.13f});
    Boite(r3d, meshes, {0.62f, 0.34f, 0.f}, {0.08f, 0.68f, 0.7f}, {0.40f, 0.25f, 0.13f});
    Boite(r3d, meshes, {-0.35f, 0.89f, 0.05f}, {0.26f, 0.26f, 0.26f}, {0.90f, 0.18f, 0.12f}, 0.55f);
    Boite(r3d, meshes, {0.10f, 0.96f, -0.15f}, {0.18f, 0.40f, 0.18f}, {0.18f, 0.45f, 0.95f}, 0.25f);
    Boite(r3d, meshes, {0.42f, 0.84f, 0.18f}, {0.16f, 0.16f, 0.16f}, {0.25f, 0.80f, 0.30f}, 0.80f);
    // Le cube mobile, a la position de la simulation au moment de CE rendu.
    const float x = AbscisseDuCube(PositionMm(etat.tempsUs));
    Boite(r3d, meshes, {x, 0.11f, 0.55f}, {0.22f, 0.22f, 0.22f}, {0.95f, 0.80f, 0.10f});
    if (devraitMm >= 0) {
        const float xd = AbscisseDuCube(devraitMm);
        Boite(r3d, meshes, {xd, 0.012f, 0.55f}, {0.34f, 0.024f, 0.34f}, {0.97f, 0.97f, 0.97f});
    }

    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

// Rend un oeil dans la cible. Relit les pixels (RGBA, de haut en bas) seulement si on en donne.
bool RendUnOeil(Rendu &r, const NkXrView &oeil, const EtatScene &etat, long long devraitMm,
                uint8 *pixels) {
    if (!r.base->BeginFrame()) return false;
    DessineLaScene(r.scene, r.base->GetCmd(), oeil, etat, devraitMm);
    r.base->Present();
    r.base->EndFrame();
    return pixels == nullptr || r.cible->ReadbackPixels(pixels);
}

// ================================================================================================
// LA TRAME : attendre, commencer, localiser, mettre a jour, rendre les deux yeux, finir.
// ================================================================================================

bool UneTrame(NkXrSession &session, NkXrSwapchain *chaines[2], Rendu &rendu, EtatScene &etat,
              long long pasUs, int numero, long long devraitMm, uint8 *pixels[2]) {
    etat.misesAJour = 0;   // le compteur est celui de la trame courante
    NkXrFrameState fs;
    if (!session.WaitFrame(fs) || !session.BeginFrame()) return false;
    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    NkXrLayerProjection couche;
    couche.space = NkXrSpaceType::NK_XR_SPACE_STAGE;
    NkXrView vues[NK_XR_EYE_COUNT];
    bool dessinee = fs.shouldRender && session.LocateViews(sol, fs.predictedDisplayTime, vues);
    if (dessinee) OuvreMinuteur(rendu, numero);

    // Rend un oeil dans sa chaine d'images : c'est ce qui depend du point de vue.
    auto rendreLOeil = [&](int oeil) -> bool {
        uint32 index = 0;
        uint8 *tampon = (pixels != nullptr) ? pixels[oeil] : nullptr;
        const bool ok = chaines[oeil]->AcquireImage(index) &&
                        RendUnOeil(rendu, vues[oeil], etat, devraitMm, tampon);
        chaines[oeil]->ReleaseImage();
        couche.views[oeil].pose.position = vues[oeil].position;
        couche.views[oeil].pose.orientation = vues[oeil].orientation;
        couche.views[oeil].fov = vues[oeil].fov;
        couche.views[oeil].swapchain = chaines[oeil];
        couche.views[oeil].imageIndex = chaines[oeil]->GetLastReleasedIndex();
        return ok;
    };

    // ===== VERSION FAUTIVE, EN COMMENTAIRE : la boucle des yeux autour de tout =====
    //F for (int oeil = 0; dessinee && oeil < 2; ++oeil) {
    //F     MettreAJourLaScene(etat, pasUs);   // FAUTE : la scene avance une fois par oeil
    //F     dessinee = rendreLOeil(oeil);
    //F }

    // ===== VERSION JUSTE : ce qui ne depend pas de l'oeil sort de la boucle =====
    // DEBUT VERSION JUSTE
    MettreAJourLaScene(etat, pasUs);   // une seule fois : la scene est la meme pour les deux yeux
    for (int oeil = 0; dessinee && oeil < 2; ++oeil) {
        dessinee = rendreLOeil(oeil);      // deux fois, et c'est tout
    }
    // FIN VERSION JUSTE

    if (dessinee) FermeMinuteur(rendu, numero);
    NkXrFrameEndInfo fin;
    fin.displayTime = fs.predictedDisplayTime;
    fin.projection = dessinee ? &couche : nullptr;
    session.EndFrame(fin);   // toujours, meme sans rien a montrer
    return dessinee;
}

// ================================================================================================
// RELEVER : 8 trames d'echauffement, puis 20 trames relevees, a cadence imposee.
// ================================================================================================

struct Ligne {
    int trame = 0;
    double gpuUs = 0.0;
    double cpuUs = 0.0;
    int scene = 0;
    long long position = 0;
};

int Relever(const char *fichier, const Reglages &g) {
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
    if (largeur == 0 || hauteur == 0 || !OuvreLeRendu(rendu, largeur, hauteur) ||
        !CreeLesChaines(*session, largeur, hauteur, chaines) || !rendu.minuteurOk) {
        std::fprintf(stderr, "[Appli] aucun rendu ou aucun minutage GPU disponible\n");
        return 1;
    }
    const long long pasUs = 1000000 / g.cadence;      // le pas de temps de la simulation
    const double periodeUs = double(pasUs);
    std::fprintf(stderr, "[Appli] echelle %d : %u x %u par oeil, cadence imposee %d, pas %lld us\n",
                 g.echelle, largeur, hauteur, g.cadence, pasUs);

    EtatScene etat;
    std::vector<Ligne> lignes;
    double depart = MaintenantUs() + 200000.0;
    int creneau = 0;
    int precedente = -1;   // l'index dans lignes de la trame dont le minuteur attend d'etre lu
    int numeroPrecedent = -1;
    bool tout_va_bien = true;

    for (int t = 0; t < kEchauffement + kReleves && tout_va_bien; ++t) {
        if (t == kEchauffement) {
            depart = MaintenantUs() + periodeUs;   // une grille neuve apres l'echauffement
            creneau = 0;
            etat = EtatScene{};                   // la simulation repart de zero
        }
        AttendJusque(depart + double(creneau++) * periodeUs);
        if (precedente >= 0) {
            lignes[size_t(precedente)].gpuUs = LitLeTempsGpu(rendu, numeroPrecedent);
            tout_va_bien = lignes[size_t(precedente)].gpuUs >= 0.0;
            precedente = -1;
        }
        const double a = MaintenantUs();
        const bool ok = UneTrame(*session, chaines, rendu, etat, pasUs, t, -1, nullptr);
        const double b = MaintenantUs();
        if (!ok) {
            tout_va_bien = false;
            break;
        }
        if (t >= kEchauffement) {
            Ligne l;
            l.trame = t - kEchauffement + 1;
            l.cpuUs = b - a;
            l.scene = etat.misesAJour;
            l.position = PositionMm(etat.tempsUs);
            lignes.push_back(l);
            precedente = int(lignes.size()) - 1;
            numeroPrecedent = t;
        }
    }
    if (precedente >= 0 && tout_va_bien) {
        lignes[size_t(precedente)].gpuUs = LitLeTempsGpu(rendu, numeroPrecedent);
        tout_va_bien = lignes[size_t(precedente)].gpuUs >= 0.0;
    }
    if (tout_va_bien) {
        std::FILE *f = std::fopen(fichier, "wb");   // "wb" : des fins de ligne LF, pas CRLF
        if (f == nullptr) {
            tout_va_bien = false;
        } else {
            for (const Ligne &l : lignes) {
                std::fprintf(f, "trame : %d, gpu : %lld, cpu : %lld, scene : %d, position : %lld\n",
                             l.trame, std::llround(l.gpuUs), std::llround(l.cpuUs), l.scene,
                             l.position);
            }
            std::fclose(f);
        }
    }
    std::fprintf(stderr, "[Appli] %zu trames relevees dans %s : %s\n", lignes.size(), fichier,
                 tout_va_bien ? "ecrit" : "ECHEC (mesure GPU invalide, recommencer)");
    FermeLaSession(*session, chaines);
    FermeLeRendu(rendu);
    NkXrSession::Destroy(session);
    return tout_va_bien ? 0 : 1;
}

// ================================================================================================
// CAPTURER : la troisieme trame, les deux yeux relus, un bandeau, la dalle ou le cube devrait etre.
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
        if (x + 5 * taille > image.Width()) break;   // jamais au-dela du bord de l'image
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
    NkImage image;
    const math::NkColor fond(20, 20, 28, 255);
    if (!image.Create(2 * l, kBandeau + h, fond, 4)) return false;
    for (uint32 y = 0; y < h; ++y) {
        uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
        const uint32 octets = 4 * l;
        std::memcpy(rangee, gauche + y * octets, octets);
        std::memcpy(rangee + octets, droit + y * octets, octets);
        for (uint32 x = 0; x < 2 * l; ++x) rangee[4 * x + 3] = 255;
        std::memset(rangee + octets - 4, 255, 8);   // le trait entre les deux yeux
    }
    Ecrit(image, 12, 8, ligne1, 3);
    Ecrit(image, 12, 36, ligne2, 2);
    return image.SavePNG(chemin);
}

int Capturer(const char *chemin, const Reglages &g) {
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
    if (largeur == 0 || hauteur == 0 || !OuvreLeRendu(rendu, largeur, hauteur) ||
        !CreeLesChaines(*session, largeur, hauteur, chaines)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    const long long pasUs = 1000000 / g.cadence;
    std::vector<uint8> pg(size_t(largeur) * hauteur * 4);
    std::vector<uint8> pd(size_t(largeur) * hauteur * 4);
    uint8 *pixels[2] = {pg.data(), pd.data()};
    EtatScene etat;
    bool ecrite = false;
    for (int t = 0; t < kEchauffement; ++t) {   // l'echauffement, sans toucher a la simulation
        EtatScene jetable;
        if (!UneTrame(*session, chaines, rendu, jetable, pasUs, t, -1, nullptr)) break;
    }
    for (int n = 1; n <= 3; ++n) {              // trois trames de simulation, la derniere est lue
        const long long devraitMm = PositionMm(pasUs * n);
        const bool derniere = (n == 3);
        if (!UneTrame(*session, chaines, rendu, etat, pasUs, kEchauffement + n, devraitMm,
                      derniere ? pixels : nullptr)) {
            break;
        }
        if (!derniere) continue;
        char ligne1[128];
        char ligne2[128];
        std::snprintf(ligne1, sizeof(ligne1), "SCENE MISE A JOUR %d FOIS PAR TRAME",
                      etat.misesAJour);
        std::snprintf(ligne2, sizeof(ligne2),
                      "POSITION %lld, ELLE DEVRAIT ETRE %lld, EN MILLIEMES, DALLE BLANCHE",
                      PositionMm(etat.tempsUs), devraitMm);
        ecrite = Ecrire(chemin, rendu, pixels[0], pixels[1], ligne1, ligne2);
    }
    std::fprintf(stderr, "[Appli] capture %s : %s\n", chemin, ecrite ? "ecrite" : "ECHEC");
    FermeLaSession(*session, chaines);
    FermeLeRendu(rendu);
    NkXrSession::Destroy(session);
    return ecrite ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    timeBeginPeriod(1);   // un Sleep(1) dure environ une milliseconde

    Reglages g;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--echelle" && i + 1 < argc) g.echelle = std::atoi(argv[++i]);
        else if (a == "--cadence" && i + 1 < argc) g.cadence = std::atoi(argv[++i]);
    }
    if (g.echelle < 100 || g.echelle > 2000 || g.cadence < 1) {
        std::fprintf(stderr, "echelle entre 100 et 2000, cadence au moins 1\n");
        return 2;
    }
    if (argc >= 3 && std::strcmp(argv[1], "releve") == 0) return Relever(argv[2], g);
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0) return Capturer(argv[2], g);
    std::fprintf(stderr, "usage : voir l'en-tete de trame.cpp\n");
    return 2;
}
