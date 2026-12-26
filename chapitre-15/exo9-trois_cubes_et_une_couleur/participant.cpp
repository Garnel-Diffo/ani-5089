// participant.cpp - un participant d'une piece partagee (chapitre 20, "Quelqu'un d'autre entre").
//
// Une instance de ce programme est UNE personne. Vingt fois par seconde, elle :
//   1. joue un geste CONNU, fonction d'une ligne de temps commune (--depart, en millisecondes de
//      l'horloge murale) : la tete tourne de gauche a droite, la main droite salue ;
//   2. envoie ses trois poses (tete, main gauche, main droite) par UDP, en diffusion, dans un
//      paquet de 92 octets : identifiant (4) + numero de trame (4) + 3 poses de 28 octets
//      (3 flottants de position + 4 flottants d'orientation) ;
//   3. lit SANS bloquer tous les paquets arrives. Un paquet dont le numero de trame ne depasse pas
//      le dernier applique pour cet envoyeur est JETE : un vieux paquet n'ecrase pas un neuf ;
//   4. IGNORE les paquets qui portent son propre identifiant. La diffusion lui renvoie ses propres
//      paquets ; s'il les appliquait, il dessinerait un cube de tete AUTOUR de sa propre camera
//      et verrait un ecran d'une seule couleur (option --sans-filtre, pour le constater).
//
// Chaque autre personne est dessinee en trois cubes : une tete aplatie, deux mains allongees dans
// leur axe avant, orientes comme les poses recues, d'une couleur propre a l'identifiant. Un repere
// jaune est colle sur la face AVANT du cube de tete : il montre ou la personne regarde.
//
// Ce qui est reel et ce qui est simule :
//   - reel : les sockets UDP, la diffusion, les paquets de 92 octets, l'horloge, le rendu ;
//   - simule : le suivi (simulateur du module NKXR, pose fixe) et le geste, qui est une fonction
//     du temps. Il n'y a pas de casque : la piece et les deux personnes sont des programmes.
//
// Usage (une commande par personne, lancees avec le MEME --depart) :
//   participant --id 1 --depart 1767000000000 --capturer vue-a.png
//   participant --id 2 --depart 1767000000000 --capturer vue-b.png
//   --duree S        duree de la session en secondes apres le depart (6 par defaut)
//   --port P         port UDP des donnees de jeu (7777 par defaut)
//   --cible ADRESSE  destination des paquets (255.255.255.255 : diffusion locale, par defaut)
//   --sans-filtre    n'ignore PAS ses propres paquets (pour voir le symptome)
//   --capturer F     dessine la vue de cette personne a t = 2 s et l'ecrit dans le fichier PNG
// L'horloge murale doit etre la meme sur les machines qui jouent ensemble.
// Compilation (kit R3D + objets NKXR, voir le chapitre 11) : ajouter ws2_32 et winmm.

#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>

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

#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;
using namespace nkentseu::xr;

namespace {

const double kPi = 3.14159265358979323846;

// ================================================================================================
// LE PAQUET : 8 octets d'en-tete + 3 poses de 28 octets = 92 octets par personne et par envoi.
// ================================================================================================

static_assert(sizeof(float) == 4, "le paquet suppose des flottants de 4 octets");

const size_t kOctetsEntete = 8;     // identifiant (4) + numero de trame (4)
const size_t kOctetsPose = 28;      // 3 flottants de position + 4 flottants d'orientation
const int kPoses = 3;               // tete, main gauche, main droite
const size_t kOctetsPaquet = kOctetsEntete + kPoses * kOctetsPose;   // 92

enum Membre { TETE = 0, MAIN_GAUCHE = 1, MAIN_DROITE = 2 };

const int kCadenceHz = 20;                        // le debit des donnees continues du chapitre
const long long kPeriodeMs = 1000 / kCadenceHz;   // 50 ms entre deux envois
const double kInstantDeCapture = 2.0;             // secondes sur la ligne de temps commune

struct Paquet {
    uint32 id = 0;
    uint32 trame = 0;
    NkXrPose pose[kPoses];
};

void EcritOctets(uint8 *&p, const void *source, size_t n) {
    std::memcpy(p, source, n);
    p += n;
}

size_t Encode(const Paquet &q, uint8 *tampon) {
    uint8 *p = tampon;
    EcritOctets(p, &q.id, 4);
    EcritOctets(p, &q.trame, 4);
    for (const NkXrPose &po : q.pose) {
        const float v[7] = {po.position.x,    po.position.y,    po.position.z,   po.orientation.x,
                            po.orientation.y, po.orientation.z, po.orientation.w};
        EcritOctets(p, v, sizeof(v));
    }
    return static_cast<size_t>(p - tampon);
}

bool Decode(const uint8 *tampon, int taille, Paquet &q) {
    if (taille != static_cast<int>(kOctetsPaquet)) return false;   // ni plus court, ni plus long
    const uint8 *p = tampon;
    std::memcpy(&q.id, p, 4);
    std::memcpy(&q.trame, p + 4, 4);
    p += kOctetsEntete;
    for (NkXrPose &po : q.pose) {
        float v[7];
        std::memcpy(v, p, sizeof(v));
        p += sizeof(v);
        po.position = NkVec3f(v[0], v[1], v[2]);
        po.orientation = NkQuatf(v[3], v[4], v[5], v[6]);
    }
    return true;
}

// ================================================================================================
// LES OPTIONS ET L'HORLOGE
// ================================================================================================

struct Options {
    uint32 id = 1;
    long long departMs = 0;   // 0 : maintenant + 1,5 s
    double duree = 6.0;
    int port = 7777;
    std::string cible = "255.255.255.255";
    const char *capturer = nullptr;
    bool sansFiltre = false;
};

long long MaintenantMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

// ================================================================================================
// LA PIECE PARTAGEE ET LE GESTE : une place par identifiant, deux personnes face a face.
// ================================================================================================

struct Place {
    float x;
    float z;
    float lacet;   // degres ; 0 regarde vers -z, un lacet positif tourne vers la gauche
};

// Deux personnes a 1,8 m l'une de l'autre, face a face autour d'une table ; deux places de plus.
const Place kPlaces[4] = {
    {-0.9f, 0.0f, -90.0f},   // 1 : regarde vers +x
    {0.9f, 0.0f, 90.0f},     // 2 : regarde vers -x
    {0.0f, -1.6f, 0.0f},     // 3 : regarde vers -z
    {0.0f, 1.6f, 180.0f},    // 4 : regarde vers +z
};

const char *const kNoms[5] = {"PARTICIPANT", "ADA", "BILAL", "CHLOE", "DAVID"};
const char *const kCouleurs[5] = {"GRIS", "ORANGE", "BLEU", "VERT", "VIOLET"};

const NkVec3f kPalette[5] = {
    NkVec3f(0.60f, 0.60f, 0.60f), NkVec3f(0.95f, 0.32f, 0.08f), NkVec3f(0.10f, 0.50f, 0.95f),
    NkVec3f(0.12f, 0.72f, 0.28f), NkVec3f(0.72f, 0.25f, 0.85f),
};

int Rang(uint32 id) {
    return (id >= 1 && id <= 4) ? static_cast<int>(id) : 0;
}

NkQuatf Orientation(const NkMat4f &m) {
    return NkQuatf(m).Normalized();
}

NkQuatf Lacet(float degres) {
    return Orientation(NkMat4f::RotationY(NkAngle::FromDeg(degres)));
}

NkQuatf Tangage(float degres) {
    return Orientation(NkMat4f::RotationX(NkAngle::FromDeg(degres)));
}

NkQuatf Roulis(float degres) {
    return Orientation(NkMat4f::RotationZ(NkAngle::FromDeg(degres)));
}

// Ce que le suivi donne au repos : la tete et les poses des deux mains, dans l'espace du sol.
struct Suivi {
    NkXrPose tete;
    NkXrPose gauche;
    NkXrPose droite;
};

// Une main dans le repere de la tete : la pose de repos plus un decalage et une rotation locale.
NkXrPose MainDansLaTete(const NkXrPose &repos, const NkVec3f &decalage, const NkQuatf &rotation) {
    NkXrPose p;
    p.position = repos.position + decalage;
    p.orientation = (repos.orientation * rotation).Normalized();
    return p;
}

// Les trois poses (dans la piece) de la personne `id` a l'instant `t` de la ligne de temps
// commune. Pose finale = suivi * mouvement : le suivi donne le repos, le geste s'y applique.
void Geste(const Suivi &suivi, uint32 id, double t, NkXrPose sortie[kPoses]) {
    const Place &place = kPlaces[(id + 3) % 4];
    const double phase = static_cast<double>(id - 1) * 2.0943951;   // un tiers de tour par personne
    const float lacet = static_cast<float>(30.0 * std::sin(2.0 * kPi * t / 4.0 + phase));
    const float salut = static_cast<float>(std::sin(2.0 * kPi * t / 0.9 + phase));

    NkXrPose piece;
    piece.position = NkVec3f(place.x, 0.0f, place.z);
    piece.orientation = Lacet(place.lacet);

    NkXrPose mvtTete;
    mvtTete.orientation = Lacet(lacet);
    sortie[TETE] = piece * (suivi.tete * mvtTete);

    const NkXrPose versLaTete = suivi.tete.Inverted();
    const NkXrPose reposG = versLaTete * suivi.gauche;
    const NkXrPose reposD = versLaTete * suivi.droite;
    const NkXrPose gauche = MainDansLaTete(reposG, NkVec3f(0.08f, 0.15f, -0.15f), Tangage(20.0f));
    const NkXrPose droite = MainDansLaTete(reposD, NkVec3f(-0.03f + 0.07f * salut, 0.52f, -0.12f),
                                           Tangage(70.0f) * Roulis(22.0f * salut));
    sortie[MAIN_GAUCHE] = sortie[TETE] * gauche;
    sortie[MAIN_DROITE] = sortie[TETE] * droite;
}

// ================================================================================================
// LE SUIVI : le simulateur du module NKXR (tete et deux mains par des actions de pose).
// ================================================================================================

struct Mains {
    NkXrActionHandle gauche = NK_XR_ACTION_INVALID;
    NkXrActionHandle droite = NK_XR_ACTION_INVALID;
};

NkXrSession *OuvreLaSession(Mains &mains) {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;   // le meme repos a chaque execution
    desc.simulator.yawDegrees = 0.0f;
    desc.simulator.pitchDegrees = 0.0f;
    desc.simulator.position = math::NkVec3f(0.0f, 1.5f, 0.0f);
    NkXrSession *session = NkXrSession::Create(desc);
    if (session == nullptr) return nullptr;

    NkXrActionSet jeu;
    NkXrActionDesc a;
    a.type = NkXrActionType::NK_XR_ACTION_POSE;
    a.name = "main gauche";
    a.usage = NkXrActionUsage::NK_XR_USAGE_GRIP_POSE_LEFT;
    mains.gauche = jeu.CreateAction(a);
    a.name = "main droite";
    a.usage = NkXrActionUsage::NK_XR_USAGE_GRIP_POSE;
    mains.droite = jeu.CreateAction(a);
    if (!session->AttachActionSet(jeu)) {
        NkXrSession::Destroy(session);
        return nullptr;
    }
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

void FermeLaSession(NkXrSession *session) {
    session->RequestExit();
    NkXrEvent evenement;
    while (session->PollEvent(evenement)) {
    }
    session->End();
    NkXrSession::Destroy(session);
}

// Joue quelques images (le simulateur a besoin d'un echantillon) puis lit les trois poses.
bool LitLeSuivi(Suivi &suivi) {
    Mains mains;
    NkXrSession *session = OuvreLaSession(mains);
    if (session == nullptr) return false;
    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    bool lu = false;
    for (int t = 0; t < 4 && !lu; ++t) {
        NkXrFrameState etat;
        if (!session->WaitFrame(etat) || !session->BeginFrame()) break;
        session->SyncActions();
        NkXrView vues[NK_XR_EYE_COUNT];
        const NkXrTime quand = etat.predictedDisplayTime;
        bool vu = etat.shouldRender && session->LocateViews(sol, quand, vues);
        vu = vu && session->LocateActionPose(mains.gauche, sol, quand, suivi.gauche);
        vu = vu && session->LocateActionPose(mains.droite, sol, quand, suivi.droite);
        if (vu) {
            suivi.tete.position = (vues[0].position + vues[1].position) * 0.5f;
            suivi.tete.orientation = vues[0].orientation;
            lu = true;
        }
        NkXrFrameEndInfo fin;
        fin.displayTime = etat.predictedDisplayTime;
        fin.projection = nullptr;
        session->EndFrame(fin);
    }
    FermeLaSession(session);
    return lu;
}

// ================================================================================================
// LE RESEAU : une prise UDP non bloquante, la diffusion, la reception et le filtre.
// ================================================================================================

SOCKET OuvreLaPrise(int port) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return INVALID_SOCKET;
    const BOOL oui = TRUE;
    // Plusieurs personnes sur la meme machine (le banc d'essai) partagent le port.
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&oui), sizeof(oui));
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&oui), sizeof(oui));
    BOOL faux = FALSE;
    DWORD octets = 0;
    // Windows renvoie sinon une erreur de lecture quand un destinataire local ferme sa prise.
    const DWORD udpConnReset = 0x9800000C;   // SIO_UDP_CONNRESET
    WSAIoctl(s, udpConnReset, &faux, sizeof(faux), nullptr, 0, &octets, nullptr, nullptr);
    sockaddr_in adresse;
    std::memset(&adresse, 0, sizeof(adresse));
    adresse.sin_family = AF_INET;
    adresse.sin_port = htons(static_cast<u_short>(port));
    adresse.sin_addr.s_addr = htonl(INADDR_ANY);
    u_long nonBloquant = 1;
    if (bind(s, reinterpret_cast<sockaddr *>(&adresse), sizeof(adresse)) != 0 ||
        ioctlsocket(s, static_cast<long>(FIONBIO), &nonBloquant) != 0) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

struct Distant {
    Paquet dernier;
    long long arriveeMs = 0;
    int appliques = 0;
    int jetes = 0;
};

struct Etat {
    std::map<uint32, Distant> distants;   // le dernier paquet APPLIQUE de chaque envoyeur
    int ignores = 0;                      // mes propres paquets, ignores
    int malformes = 0;
    int envoyes = 0;
};

// Lit tout ce qui est arrive, sans jamais attendre (la prise est non bloquante).
void Recois(SOCKET prise, const Options &o, Etat &e, long long maintenant) {
    uint8 tampon[512];
    for (int i = 0; i < 256; ++i) {
        const int n = recvfrom(prise, reinterpret_cast<char *>(tampon), sizeof(tampon), 0, nullptr,
                               nullptr);
        if (n < 0) break;   // WSAEWOULDBLOCK : plus rien a lire
        Paquet p;
        if (!Decode(tampon, n, p)) {
            ++e.malformes;
            continue;
        }
        if (p.id == o.id && !o.sansFiltre) {   // le filtre : on ne se dessine pas soi-meme
            ++e.ignores;
            continue;
        }
        Distant &d = e.distants[p.id];
        if (d.appliques > 0 && p.trame <= d.dernier.trame) {   // vieux ou doublon : on jette
            ++d.jetes;
            continue;
        }
        d.dernier = p;
        d.arriveeMs = maintenant;
        ++d.appliques;
    }
}

// ================================================================================================
// LE RENDU : un peripherique DirectX 11 hors ecran et une vue a la premiere personne.
// ================================================================================================

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;
    NkRenderer *scene = nullptr;
    NkOffscreenTarget *cible = nullptr;
    uint32 largeur = 0;
    uint32 hauteur = 0;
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
    od.name = "Piece";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;
    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, largeur, hauteur);
    cfg.Disable(NK_SS_RENDER2D);
    cfg.Disable(NK_SS_TEXT);
    cfg.Disable(NK_SS_OVERLAY);
    cfg.Enable(NK_SS_OFFSCREEN);
    cfg.postProcess.ssao = false;
    r.scene = NkRenderer::Create(r.device, cfg);
    if (r.scene == nullptr || !r.scene->Initialize()) return false;
    r.scene->SetFinalColorTarget(r.base->GetTextures()->GetRHIHandle(r.cible->GetColorResult()));
    return true;
}

void FermeLeRendu(Rendu &r) {
    if (r.scene != nullptr) NkRenderer::Destroy(r.scene);
    if (r.base != nullptr) NkRenderer::Destroy(r.base);
    if (r.device != nullptr) NkDeviceFactory::Destroy(r.device);
}

void Cube(NkRender3D *r3d, NkMeshSystem *meshes, const NkMat4f &transform, const NkVec3f &centre,
          const NkVec3f &taille, const NkVec3f &teinte) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = transform * NkMat4f::Translate(centre) * NkMat4f::Scale(taille);
    dc.aabb = {{-20.f, -20.f, -20.f}, {20.f, 20.f, 20.f}};
    dc.castShadow = false;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 1.f;
    r3d->Submit(dc);
}

// Une autre personne : TROIS cubes orientes comme les poses recues, plus le repere de regard.
void DessineLaPersonne(NkRender3D *r3d, NkMeshSystem *meshes, const Paquet &p) {
    const NkVec3f teinte = kPalette[Rang(p.id)];
    const NkVec3f claire = teinte * 0.80f + NkVec3f(0.20f, 0.20f, 0.20f);
    const NkMat4f tete = p.pose[TETE].ToMat4();
    // 1. la tete, aplatie : 20 cm de large, 13 cm de haut, 22 cm de profondeur ; l'avant est -z.
    Cube(r3d, meshes, tete, NkVec3f(0.f, 0.f, 0.f), NkVec3f(0.20f, 0.13f, 0.22f), teinte);
    // Le repere de regard : un bloc jaune colle sur la face AVANT, qui depasse de 7 cm.
    Cube(r3d, meshes, tete, NkVec3f(0.f, -0.005f, -0.145f), NkVec3f(0.07f, 0.06f, 0.07f),
         NkVec3f(1.0f, 0.85f, 0.10f));
    // 2 et 3. les deux mains, allongees le long de leur axe avant, de la couleur de la personne.
    for (int m = MAIN_GAUCHE; m <= MAIN_DROITE; ++m) {
        Cube(r3d, meshes, p.pose[m].ToMat4(), NkVec3f(0.f, 0.f, -0.08f),
             NkVec3f(0.06f, 0.05f, 0.20f), claire);
    }
}

void DessineLaPiece(NkRenderer *renderer, NkICommandBuffer *cmd, const NkXrPose &oeil,
                    const Etat &e, float aspect) {
    NkRender3D *r3d = renderer->GetRender3D();
    NkMeshSystem *meshes = renderer->GetMeshSystem();
    renderer->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = renderer->GetMaterialCollection()) {
        mc->Upload();
    }
    NkCamera3DData cd;
    cd.position = oeil.position;
    cd.target = oeil.position + NkXrForward(oeil.orientation);
    cd.up = NkXrUp(oeil.orientation);
    cd.fovY = 62.0f;
    cd.aspect = aspect;
    cd.nearPlane = 0.03f;
    cd.farPlane = 60.f;
    NkSceneContext sctx;
    sctx.camera = NkCamera3D(cd);
    sctx.time = 0.f;
    r3d->SetIBLStrength(0.45f);
    NkLightDesc lumiere;
    lumiere.type = NkLightType::NK_DIRECTIONAL;
    lumiere.direction = {-0.3f, -1.f, -0.4f};
    lumiere.color = {1.f, 1.f, 1.f};
    lumiere.intensity = 2.6f;
    lumiere.castShadow = false;
    sctx.lights.PushBack(lumiere);
    r3d->BeginScene(sctx);

    const NkMat4f monde = NkMat4f::Identity();
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({14.f, 1.f, 14.f});
    sol.aabb = {{-7.f, -1.f, -7.f}, {7.f, 1.f, 7.f}};
    sol.castShadow = false;
    sol.tint = {0.34f, 0.33f, 0.31f};
    sol.metallic = 0.f;
    sol.roughness = 1.f;
    r3d->Submit(sol);
    // Un repere au sol : une ligne par metre.
    const NkVec3f ligne(0.58f, 0.58f, 0.55f);
    for (int i = -4; i <= 4; ++i) {
        Cube(r3d, meshes, monde, NkVec3f(float(i), 0.004f, 0.f), NkVec3f(0.02f, 0.008f, 8.0f),
             ligne);
        Cube(r3d, meshes, monde, NkVec3f(0.f, 0.004f, float(i)), NkVec3f(8.0f, 0.008f, 0.02f),
             ligne);
    }
    // La salle : deux murs de bout de couleurs differentes, deux murs de cote, deux piliers.
    Cube(r3d, meshes, monde, NkVec3f(-3.6f, 1.3f, 0.f), NkVec3f(0.2f, 2.6f, 7.4f),
         NkVec3f(0.34f, 0.28f, 0.22f));
    Cube(r3d, meshes, monde, NkVec3f(3.6f, 1.3f, 0.f), NkVec3f(0.2f, 2.6f, 7.4f),
         NkVec3f(0.22f, 0.30f, 0.27f));
    Cube(r3d, meshes, monde, NkVec3f(0.f, 1.3f, -3.6f), NkVec3f(7.4f, 2.6f, 0.2f),
         NkVec3f(0.42f, 0.42f, 0.44f));
    Cube(r3d, meshes, monde, NkVec3f(0.f, 1.3f, 3.6f), NkVec3f(7.4f, 2.6f, 0.2f),
         NkVec3f(0.42f, 0.42f, 0.44f));
    Cube(r3d, meshes, monde, NkVec3f(0.f, 1.3f, -2.4f), NkVec3f(0.3f, 2.6f, 0.3f),
         NkVec3f(0.50f, 0.50f, 0.56f));
    Cube(r3d, meshes, monde, NkVec3f(0.f, 1.3f, 2.4f), NkVec3f(0.3f, 2.6f, 0.3f),
         NkVec3f(0.50f, 0.50f, 0.56f));
    // La table du milieu, avec l'objet partage dessus.
    const NkVec3f bois(0.42f, 0.28f, 0.16f);
    Cube(r3d, meshes, monde, NkVec3f(0.f, 0.74f, 0.f), NkVec3f(1.0f, 0.06f, 0.6f), bois);
    for (int i = 0; i < 4; ++i) {
        const float dx = (i & 1) ? 0.45f : -0.45f;
        const float dz = (i & 2) ? 0.25f : -0.25f;
        Cube(r3d, meshes, monde, NkVec3f(dx, 0.36f, dz), NkVec3f(0.06f, 0.72f, 0.06f), bois);
    }
    Cube(r3d, meshes, monde, NkVec3f(0.f, 0.83f, 0.f), NkVec3f(0.12f, 0.12f, 0.12f),
         NkVec3f(0.95f, 0.95f, 0.90f));

    for (const auto &kv : e.distants) {
        DessineLaPersonne(r3d, meshes, kv.second.dernier);
    }
    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

const uint32 kBandeau = 96;

struct Glyphe {
    char code;
    const char *points;
};

const Glyphe kPolice[] = {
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
    {'/', "00001000010001000100010001000010000"}, {'+', "00000001000010011111001000010000000"},
    {'=', "00000000001111100000111110000000000"}, {'%', "11001110010001000100010011100110011"},
    {'(', "00010001000100001000010000010000010"}, {')', "01000001000001000010000100010001000"},
};

const char *PointsDe(char c) {
    const char majuscule = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    for (const Glyphe &g : kPolice) {
        if (g.code == majuscule) return g.points;
    }
    return nullptr;
}

void Ecrit(NkImage &image, int x, int y, const std::string &texte, int taille) {
    for (const char c : texte) {
        const char *points = PointsDe(c);
        if (points != nullptr) {
            for (int p = 0; p < 35; ++p) {
                if (points[p] != '1') continue;
                for (int dy = 0; dy < taille; ++dy) {
                    const int ligne = y + (p / 5) * taille + dy;
                    if (ligne < 0 || ligne >= image.Height()) continue;
                    uint8 *rangee = image.RowPtr(ligne);
                    for (int dx = 0; dx < taille; ++dx) {
                        const int colonne = x + (p % 5) * taille + dx;
                        if (colonne < 0 || colonne >= image.Width()) continue;
                        std::memset(rangee + 4 * colonne, 255, 4);
                    }
                }
            }
        }
        x += 6 * taille;
    }
}

// La couleur la plus frequente de l'image (16 niveaux par canal), en milliemes des pixels.
int CouleurDominante(const std::vector<uint8> &pixels) {
    std::vector<int> seaux(4096, 0);
    const size_t n = pixels.size() / 4;
    for (size_t i = 0; i < n; ++i) {
        const int r = pixels[4 * i] >> 4;
        const int g = pixels[4 * i + 1] >> 4;
        const int b = pixels[4 * i + 2] >> 4;
        ++seaux[static_cast<size_t>((r << 8) | (g << 4) | b)];
    }
    const int meilleur = *std::max_element(seaux.begin(), seaux.end());
    return static_cast<int>((static_cast<long long>(meilleur) * 1000) / static_cast<long long>(n));
}

// Dessine la vue de la personne a l'instant de capture et l'ecrit, avec un bandeau de chiffres.
bool Capture(Rendu &rendu, const Options &o, const Etat &e, const Suivi &suivi, long long departMs,
             long long lateMs, int &dominante) {
    NkXrPose moi[kPoses];
    Geste(suivi, o.id, kInstantDeCapture, moi);
    const uint32 largeur = rendu.largeur;
    const uint32 hauteur = rendu.hauteur;
    std::vector<uint8> pixels(static_cast<size_t>(largeur) * hauteur * 4);
    if (!rendu.base->BeginFrame()) return false;
    DessineLaPiece(rendu.scene, rendu.base->GetCmd(), moi[TETE], e,
                   static_cast<float>(largeur) / static_cast<float>(hauteur));
    rendu.base->Present();
    rendu.base->EndFrame();
    if (!rendu.cible->ReadbackPixels(pixels.data())) return false;
    dominante = CouleurDominante(pixels);

    NkImage image;
    const math::NkColor fond(20, 20, 28, 255);
    if (!image.Create(largeur, kBandeau + hauteur, fond, 4)) return false;
    for (uint32 y = 0; y < hauteur; ++y) {
        uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
        std::memcpy(rangee, pixels.data() + static_cast<size_t>(y) * 4 * largeur,
                    static_cast<size_t>(4) * largeur);
        for (uint32 x = 0; x < largeur; ++x) rangee[4 * x + 3] = 255;
    }
    char ligne[240];
    std::snprintf(ligne, sizeof(ligne), "%s (%s, ID %u) - T = %.3f S SUR LA LIGNE DE TEMPS COMMUNE",
                  kNoms[Rang(o.id)], kCouleurs[Rang(o.id)], static_cast<unsigned>(o.id),
                  kInstantDeCapture);
    Ecrit(image, 12, 6, ligne, 3);
    int y = 36;
    int montrees = 0;
    for (const auto &kv : e.distants) {
        if (montrees++ >= 2) break;
        const Distant &d = kv.second;
        const long long envoiMs = static_cast<long long>(d.dernier.trame - 1) * kPeriodeMs;
        const long long ageMs = static_cast<long long>(kInstantDeCapture * 1000.0) - envoiMs;
        const long long arriveeMs = d.arriveeMs - (departMs + envoiMs);
        std::snprintf(ligne, sizeof(ligne),
                      "JE VOIS %s (%s, ID %u) : TRAME %u ENVOYEE A T = %.2f S, "
                      "AGE %lld MS, ARRIVEE +%lld MS",
                      kNoms[Rang(kv.first)], kCouleurs[Rang(kv.first)],
                      static_cast<unsigned>(kv.first), static_cast<unsigned>(d.dernier.trame),
                      double(envoiMs) / 1000.0, ageMs, arriveeMs);
        Ecrit(image, 12, y, ligne, 2);
        y += 20;
    }
    int jetes = 0;
    for (const auto &kv : e.distants) jetes += kv.second.jetes;
    int appliques = 0;
    for (const auto &kv : e.distants) appliques += kv.second.appliques;
    if (o.sansFiltre) {
        std::snprintf(ligne, sizeof(ligne),
                      "FILTRE COUPE : MES PROPRES PAQUETS SONT APPLIQUES (%d APPLIQUES, %d JETES)",
                      appliques, jetes);
    } else {
        std::snprintf(ligne, sizeof(ligne),
                      "PAQUETS : %d APPLIQUES, %d JETES (TROP VIEUX), %d A MOI IGNORES (ID %u)",
                      appliques, jetes, e.ignores, static_cast<unsigned>(o.id));
    }
    Ecrit(image, 12, y, ligne, 2);
    (void)lateMs;
    return image.SavePNG(o.capturer);
}

// ================================================================================================
// LA SESSION : attendre le depart, envoyer a 20 Hz, lire sans bloquer, capturer a t = 2 s.
// ================================================================================================

int Session(const Options &o) {
    Suivi suivi;
    if (!LitLeSuivi(suivi)) {
        std::fprintf(stderr, "[Appli] pas de suivi (simulateur NKXR)\n");
        return 1;
    }
    WSADATA donnees;
    if (WSAStartup(MAKEWORD(2, 2), &donnees) != 0) return 1;
    timeBeginPeriod(1);   // des attentes de 1 ms, pas de 15 ms
    const SOCKET prise = OuvreLaPrise(o.port);
    if (prise == INVALID_SOCKET) {
        std::fprintf(stderr, "[Appli] prise UDP impossible sur le port %d\n", o.port);
        return 1;
    }
    sockaddr_in cible;
    std::memset(&cible, 0, sizeof(cible));
    cible.sin_family = AF_INET;
    cible.sin_port = htons(static_cast<u_short>(o.port));
    if (inet_pton(AF_INET, o.cible.c_str(), &cible.sin_addr) != 1) {
        std::fprintf(stderr, "[Appli] adresse de destination invalide : %s\n", o.cible.c_str());
        return 2;
    }

    Rendu rendu;
    const bool avecRendu = o.capturer != nullptr;
    if (avecRendu && !OuvreLeRendu(rendu, 1280, 720)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    const long long depart = o.departMs != 0 ? o.departMs : MaintenantMs() + 1500;
    if (MaintenantMs() > depart) {
        std::fprintf(stderr, "[Appli] depart depasse de %lld ms (initialisation trop lente)\n",
                     MaintenantMs() - depart);
    }
    while (MaintenantMs() < depart) Sleep(1);

    Etat etat;
    const long long fin = depart + static_cast<long long>(o.duree * 1000.0);
    const long long instantCapture = static_cast<long long>(kInstantDeCapture * 1000.0);
    long long dernierCreneau = -1;
    bool captureFaite = !avecRendu;
    int dominante = 0;
    long long lateMs = 0;
    int echecs = 0;
    for (;;) {
        const long long maintenant = MaintenantMs();
        if (maintenant >= fin) break;
        Recois(prise, o, etat, maintenant);
        const long long creneau = (maintenant - depart) / kPeriodeMs;
        if (creneau > dernierCreneau) {   // un envoi par creneau de 50 ms
            Paquet p;
            p.id = o.id;
            p.trame = static_cast<uint32>(creneau + 1);
            Geste(suivi, o.id, static_cast<double>(creneau * kPeriodeMs) / 1000.0, p.pose);
            uint8 tampon[kOctetsPaquet];
            const size_t n = Encode(p, tampon);
            const int envoye = sendto(prise, reinterpret_cast<const char *>(tampon),
                                      static_cast<int>(n), 0,
                                      reinterpret_cast<const sockaddr *>(&cible), sizeof(cible));
            if (envoye == static_cast<int>(n)) {
                ++etat.envoyes;
            } else if (++echecs == 1) {
                std::fprintf(stderr, "[Appli] envoi impossible (erreur %d)\n", WSAGetLastError());
            }
            dernierCreneau = creneau;
        }
        if (!captureFaite && maintenant - depart >= instantCapture) {
            lateMs = maintenant - (depart + instantCapture);
            Recois(prise, o, etat, MaintenantMs());
            captureFaite = true;
            const bool ecrite = Capture(rendu, o, etat, suivi, depart, lateMs, dominante);
            std::fprintf(stderr, "[Appli] capture %s : %s\n", o.capturer,
                         ecrite ? "ecrite" : "ECHEC");
            if (!ecrite) return 1;
            std::printf("capture a t = %.3f s (retard %lld ms), couleur dominante %d/1000\n",
                        kInstantDeCapture, lateMs, dominante);
        }
        Sleep(1);
    }
    int appliques = 0;
    int jetes = 0;
    for (const auto &kv : etat.distants) {
        appliques += kv.second.appliques;
        jetes += kv.second.jetes;
    }
    std::printf("participant %u : envoyes %d (%d octets chacun), appliques %d, jetes %d, "
                "ignores %d, malformes %d\n",
                static_cast<unsigned>(o.id), etat.envoyes, static_cast<int>(kOctetsPaquet),
                appliques, jetes, etat.ignores, etat.malformes);
    if (avecRendu) FermeLeRendu(rendu);
    closesocket(prise);
    timeEndPeriod(1);
    WSACleanup();
    return captureFaite ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // des fins de ligne LF, meme redirige dans un fichier
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool suite = i + 1 < argc;
        if (a == "--id" && suite) {
            o.id = static_cast<uint32>(std::atoi(argv[++i]));
        } else if (a == "--depart" && suite) {
            o.departMs = std::atoll(argv[++i]);
        } else if (a == "--duree" && suite) {
            o.duree = std::atof(argv[++i]);
        } else if (a == "--port" && suite) {
            o.port = std::atoi(argv[++i]);
        } else if (a == "--cible" && suite) {
            o.cible = argv[++i];
        } else if (a == "--capturer" && suite) {
            o.capturer = argv[++i];
        } else if (a == "--sans-filtre") {
            o.sansFiltre = true;
        } else {
            std::fprintf(stderr, "usage : voir l'en-tete de participant.cpp\n");
            return 2;
        }
    }
    if (o.id < 1) {
        std::fprintf(stderr, "[Appli] l'identifiant doit valoir au moins 1\n");
        return 2;
    }
    return Session(o);
}
