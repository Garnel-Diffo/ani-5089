// banc.cpp - le banc du debit et du glissement (chapitre 20, "Quelqu'un d'autre entre").
//
// Quatre mesures, sur de VRAIS paquets UDP (la boucle locale, 127.0.0.1) et le vrai paquet du
// chapitre : identifiant (4) + numero de trame (4) + 3 poses de 28 octets = 92 octets.
//
//   banc debit                 six lignes "personnes : 8, cadence : 20, octets : 92, debit :
//                              14720".
//                              Pour chaque configuration, le programme construit le paquet,
//                              l'envoie par sendto (une seconde de trafic : personnes x cadence
//                              paquets) et COMPTE les octets que sendto declare envoyes, en-tete
//                              compris.
//   banc interpolation         une main distante envoyee a 20 Hz, affichee a 72 Hz : pour chaque
//                              image, la fraction de l'intervalle entre deux paquets (en milliemes)
//                              et la position affichee (en mm), par lerp de la position et slerp
//                              de l'orientation entre les deux poses qui encadrent l'instant
//                              affiche.
//   banc extrapolation         ce qui s'affiche quand plus rien n'arrive : la derniere pose tenue,
//                              l'extrapolation BORNEE a 100 ms, et celle sans borne (a comparer).
//   banc saccade FICHIER.png   la capture : les 12 dernieres images affichees de la main distante,
//                              sans interpolation (en haut) puis avec (en bas), superposees.
//
// Ce qui est reel et ce qui est simule : les paquets, les sockets, l'horloge et le rendu sont
// reels ; la main est une main d'essai qui balaie 1,2 m a 2 m/s (un geste de banc, pas un geste
// humain) ; l'affichage a 72 Hz est une boucle qui calcule l'image, sans casque.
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
#include <string>
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;
using namespace nkentseu::xr;

namespace {

// ================================================================================================
// LE PAQUET : 8 octets d'en-tete + 3 poses de 28 octets = 92 octets par personne et par envoi.
// ================================================================================================

static_assert(sizeof(float) == 4, "le paquet suppose des flottants de 4 octets");

const size_t kOctetsEntete = 8;     // identifiant (4) + numero de trame (4)
const size_t kOctetsPose = 28;      // 3 flottants de position + 4 flottants d'orientation
const int kPoses = 3;               // tete, main gauche, main droite
const size_t kOctetsPaquet = kOctetsEntete + kPoses * kOctetsPose;   // 92

enum Membre { TETE = 0, MAIN_GAUCHE = 1, MAIN_DROITE = 2 };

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
// LES CONSTANTES DU BANC
// ================================================================================================

const double kPeriodeEnvoiMs = 50.0;                       // 20 Hz
const double kPeriodeImageMs = 1000.0 / 72.0;              // 72 Hz
const double kRetardInterpolationMs = kPeriodeEnvoiMs;     // un intervalle d'envoi de retard
const double kBorneExtrapolationMs = 100.0;                // chapitre 10 : jamais plus de 100 ms
const int kPort = 7790;
const uint32 kDerniereTrame = 12;                          // 13 paquets : la main balaie 1,2 m

// La main d'essai : elle part de z = -0,6 m et avance a 2 m/s, soit 100 mm par paquet.
const double kVitesse = 2.0;
const double kDepartZ = -0.6;

double TrameMs(uint32 trame) {
    return static_cast<double>(trame) * kPeriodeEnvoiMs;
}

NkQuatf Lacet(float degres) {
    return NkQuatf(NkMat4f::RotationY(NkAngle::FromDeg(degres))).Normalized();
}

// Le paquet de la personne `id` a la trame `trame` : la tete et la main gauche immobiles, la main
// droite balayant l'espace. Toutes les poses regardent vers -x, vers celui qui regarde.
Paquet FabriqueLePaquet(uint32 id, uint32 trame) {
    const double t = TrameMs(trame) / 1000.0;
    Paquet p;
    p.id = id;
    p.trame = trame;
    p.pose[TETE].position = NkVec3f(0.95f, 1.5f, 0.0f);
    p.pose[MAIN_GAUCHE].position = NkVec3f(0.75f, 1.2f, 0.30f);
    const float z = static_cast<float>(kDepartZ + kVitesse * t);
    p.pose[MAIN_DROITE].position = NkVec3f(0.55f, 1.25f, z);
    for (NkXrPose &pose : p.pose) pose.orientation = Lacet(90.0f);
    return p;
}

// La position affichee de la main droite, en millimetres depuis le depart du balayage.
double PositionMm(const NkXrPose &main) {
    return (static_cast<double>(main.position.z) - kDepartZ) * 1000.0;
}

// ================================================================================================
// L'HORLOGE ET LA LIAISON : une boucle locale, une prise qui envoie et une qui recoit.
// ================================================================================================

double MaintenantMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

// Attend sans trop chauffer : on dort tant qu'il reste plus de 2 ms, puis on tourne.
void AttendJusqua(double ms) {
    while (MaintenantMs() < ms) {
        if (ms - MaintenantMs() > 2.0) Sleep(1);
    }
}

struct Liaison {
    SOCKET emet = INVALID_SOCKET;
    SOCKET recoit = INVALID_SOCKET;
    sockaddr_in destination;
};

bool OuvreLaLiaison(Liaison &l) {
    WSADATA donnees;
    if (WSAStartup(MAKEWORD(2, 2), &donnees) != 0) return false;
    timeBeginPeriod(1);   // des attentes de 1 ms, pas de 15 ms
    std::memset(&l.destination, 0, sizeof(l.destination));
    l.destination.sin_family = AF_INET;
    l.destination.sin_port = htons(static_cast<u_short>(kPort));
    inet_pton(AF_INET, "127.0.0.1", &l.destination.sin_addr);
    l.recoit = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    l.emet = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (l.recoit == INVALID_SOCKET || l.emet == INVALID_SOCKET) return false;
    const int grand = 1 << 20;   // de la place pour une seconde de trafic a 16 personnes et 72 Hz
    setsockopt(l.recoit, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char *>(&grand),
               sizeof(grand));
    BOOL faux = FALSE;
    DWORD octets = 0;
    const DWORD udpConnReset = 0x9800000C;   // SIO_UDP_CONNRESET
    WSAIoctl(l.recoit, udpConnReset, &faux, sizeof(faux), nullptr, 0, &octets, nullptr, nullptr);
    u_long nonBloquant = 1;
    return bind(l.recoit, reinterpret_cast<const sockaddr *>(&l.destination),
                sizeof(l.destination)) == 0 &&
           ioctlsocket(l.recoit, static_cast<long>(FIONBIO), &nonBloquant) == 0;
}

void FermeLaLiaison(Liaison &l) {
    closesocket(l.emet);
    closesocket(l.recoit);
    timeEndPeriod(1);
    WSACleanup();
}

// Construit le paquet, l'envoie et rend le nombre d'octets que sendto declare envoyes.
int Envoie(const Liaison &l, const Paquet &p) {
    uint8 tampon[kOctetsPaquet];
    const size_t n = Encode(p, tampon);
    const int envoye = sendto(l.emet, reinterpret_cast<const char *>(tampon), static_cast<int>(n),
                              0, reinterpret_cast<const sockaddr *>(&l.destination),
                              sizeof(l.destination));
    return envoye > 0 ? envoye : 0;
}

// Lit tout ce qui est arrive, sans attendre. Rend les paquets valides, compte tous les octets.
void Draine(const Liaison &l, std::vector<Paquet> &sortie, long long &octets) {
    uint8 tampon[512];
    for (;;) {
        const int n = recvfrom(l.recoit, reinterpret_cast<char *>(tampon), sizeof(tampon), 0,
                               nullptr, nullptr);
        if (n < 0) break;
        octets += n;
        Paquet p;
        if (Decode(tampon, n, p)) sortie.push_back(p);
    }
}

// ================================================================================================
// LE TAMPON DE RECEPTION ET LES TROIS POLITIQUES D'AFFICHAGE
// ================================================================================================

// Les paquets APPLIQUES d'une personne distante. Un paquet dont le numero ne depasse pas le dernier
// est jete. `decalage` est le plus petit ecart observe entre l'heure locale d'arrivee et l'heure
// d'envoi inscrite par le numero de trame : il aligne l'horloge de l'envoyeur sur la notre.
struct Tampon {
    std::vector<Paquet> paquets;
    double decalage = 1e18;
    int jetes = 0;

    void Ajoute(const Paquet &p, double arriveeMs) {
        if (!paquets.empty() && p.trame <= paquets.back().trame) {
            ++jetes;
            return;
        }
        paquets.push_back(p);
        decalage = std::min(decalage, arriveeMs - TrameMs(p.trame));
    }
    // L'heure d'envoi (sur la ligne de temps de l'envoyeur) qui correspond a l'heure locale.
    double HeureEnvoi(double maintenantMs) const {
        return maintenantMs - decalage;
    }
};

struct Affiche {
    bool valide = false;
    NkXrPose pose[kPoses];
    int fraction = 0;   // milliemes de l'intervalle entre deux paquets
};

NkXrPose Melange(const NkXrPose &a, const NkXrPose &b, float f) {
    NkXrPose r;
    r.position = a.position + (b.position - a.position) * f;      // lerp de la position
    r.orientation = a.orientation.SLerp(b.orientation, f);        // slerp de l'orientation
    return r;
}

// 1. SANS interpolation : on affiche la derniere pose recue, telle quelle.
Affiche SansInterpolation(const Tampon &t) {
    Affiche a;
    if (t.paquets.empty()) return a;
    for (int i = 0; i < kPoses; ++i) a.pose[i] = t.paquets.back().pose[i];
    a.valide = true;
    return a;
}

// 2. AVEC interpolation : on affiche l'instant `maintenant - un intervalle d'envoi`, qui tombe
// toujours entre deux paquets deja recus ; on melange les deux poses qui l'encadrent.
Affiche AvecInterpolation(const Tampon &t, double maintenantMs, double &heureAffichee) {
    Affiche a;
    heureAffichee = t.HeureEnvoi(maintenantMs) - kRetardInterpolationMs;
    for (size_t i = 0; i + 1 < t.paquets.size(); ++i) {
        const Paquet &avant = t.paquets[i];
        const Paquet &apres = t.paquets[i + 1];
        if (apres.trame != avant.trame + 1) continue;   // un trou : on n'interpole pas par dessus
        const double debut = TrameMs(avant.trame);
        if (heureAffichee < debut || heureAffichee > debut + kPeriodeEnvoiMs) continue;
        const double f = (heureAffichee - debut) / kPeriodeEnvoiMs;
        for (int m = 0; m < kPoses; ++m) {
            a.pose[m] = Melange(avant.pose[m], apres.pose[m], static_cast<float>(f));
        }
        a.fraction = static_cast<int>(std::lround(f * 1000.0));
        a.valide = true;
        break;
    }
    return a;
}

// 3. Quand plus rien n'arrive : on continue avec la derniere vitesse, mais au plus
// `borneMs` millisecondes apres la derniere pose recue ; au dela, on tient la pose atteinte.
NkXrPose Extrapole(const Tampon &t, double maintenantMs, double borneMs, double &ageMs) {
    const Paquet &dernier = t.paquets.back();
    ageMs = std::max(0.0, t.HeureEnvoi(maintenantMs) - TrameMs(dernier.trame));
    if (t.paquets.size() < 2) return dernier.pose[MAIN_DROITE];
    const Paquet &avantDernier = t.paquets[t.paquets.size() - 2];
    const float dt = static_cast<float>((TrameMs(dernier.trame) - TrameMs(avantDernier.trame)) /
                                        1000.0);
    NkXrVelocity v;
    v.linear = (dernier.pose[MAIN_DROITE].position - avantDernier.pose[MAIN_DROITE].position) *
               (1.0f / dt);
    v.angular = NkXrAngularVelocity(avantDernier.pose[MAIN_DROITE].orientation,
                                    dernier.pose[MAIN_DROITE].orientation, dt);
    const double dureeMs = std::min(ageMs, borneMs);
    return NkXrExtrapolate(dernier.pose[MAIN_DROITE], v, static_cast<float>(dureeMs / 1000.0));
}

// ================================================================================================
// LA SCENE DU BANC : l'envoyeur emet a 20 Hz, l'afficheur tourne a 72 Hz, dans le meme programme.
// ================================================================================================

// Joue `dureeMs` millisecondes : envoie les trames 0 a kDerniereTrame a l'heure de leur numero,
// lit sans bloquer, et appelle `image(n, maintenant, tampon)` 72 fois par seconde.
template <class F>
void Joue(const Liaison &l, Tampon &tampon, double dureeMs, F image) {
    const double debut = MaintenantMs();
    uint32 trame = 0;
    int n = 0;
    for (;;) {
        const double maintenant = MaintenantMs() - debut;
        if (maintenant >= dureeMs) break;
        std::vector<Paquet> recus;
        long long octets = 0;
        Draine(l, recus, octets);
        for (const Paquet &p : recus) tampon.Ajoute(p, maintenant);
        if (trame <= kDerniereTrame && maintenant >= TrameMs(trame)) {
            Envoie(l, FabriqueLePaquet(2, trame));
            ++trame;
        }
        if (maintenant >= static_cast<double>(n) * kPeriodeImageMs) {
            image(n, maintenant, tampon);
            ++n;
        }
        Sleep(1);
    }
}

// ================================================================================================
// LES MESURES
// ================================================================================================

int Debit() {
    Liaison l;
    if (!OuvreLaLiaison(l)) {
        std::fprintf(stderr, "[Appli] liaison impossible\n");
        return 1;
    }
    struct Config {
        int personnes;
        int cadence;
    };
    const Config configs[] = {{2, 20}, {8, 20}, {16, 20}, {2, 72}, {8, 72}, {16, 72}};
    for (const Config &c : configs) {
        const int total = c.personnes * c.cadence;   // une seconde de trafic
        long long envoyes = 0;
        long long octetsEnvoyes = 0;
        long long octetsRecus = 0;
        std::vector<Paquet> recus;
        const double debut = MaintenantMs();
        for (int k = 0; k < total; ++k) {
            AttendJusqua(debut + static_cast<double>(k) * 1000.0 / static_cast<double>(total));
            const int n = Envoie(l, FabriqueLePaquet(static_cast<uint32>(k % c.personnes + 1),
                                                     static_cast<uint32>(k / c.personnes)));
            if (n > 0) {
                octetsEnvoyes += n;
                ++envoyes;
            }
            recus.clear();
            Draine(l, recus, octetsRecus);
        }
        const double fin = MaintenantMs();
        AttendJusqua(fin + 40.0);
        recus.clear();
        Draine(l, recus, octetsRecus);
        const long long parEnvoi = envoyes > 0 ? octetsEnvoyes / envoyes : 0;
        std::printf("personnes : %d, cadence : %d, octets : %lld, debit : %lld\n", c.personnes,
                    c.cadence, parEnvoi, octetsEnvoyes);
        std::fprintf(stderr, "  %lld paquets envoyes en %.0f ms, %lld octets recus\n", envoyes,
                     fin - debut, octetsRecus);
    }
    FermeLaLiaison(l);
    return 0;
}

struct ImageAffichee {
    double heureMs;     // l'heure d'envoi affichee
    int fraction;
    double avecMm;      // position affichee avec interpolation
    double sansMm;      // position affichee sans interpolation
};

// Joue le balayage et rend les images affichees (avec et sans interpolation).
bool Balayage(std::vector<ImageAffichee> &images) {
    Liaison l;
    if (!OuvreLaLiaison(l)) {
        std::fprintf(stderr, "[Appli] liaison impossible\n");
        return false;
    }
    Tampon tampon;
    Joue(l, tampon, TrameMs(kDerniereTrame) + 350.0,
         [&images](int, double maintenant, const Tampon &t) {
             double heure = 0.0;
             const Affiche avec = AvecInterpolation(t, maintenant, heure);
             const Affiche sans = SansInterpolation(t);
             if (!avec.valide || !sans.valide) return;
             ImageAffichee im;
             im.heureMs = heure;
             im.fraction = avec.fraction;
             im.avecMm = PositionMm(avec.pose[MAIN_DROITE]);
             im.sansMm = PositionMm(sans.pose[MAIN_DROITE]);
             images.push_back(im);
         });
    std::fprintf(stderr, "  %d paquets appliques, %d jetes, decalage d'horloge %.1f ms\n",
                 static_cast<int>(tampon.paquets.size()), tampon.jetes, tampon.decalage);
    FermeLaLiaison(l);
    return tampon.paquets.size() == kDerniereTrame + 1 && images.size() >= 24;
}

// Le plus grand ecart entre deux images consecutives (millimetres).
double PlusGrandPas(const std::vector<ImageAffichee> &images, bool avec) {
    double pas = 0.0;
    for (size_t i = 1; i < images.size(); ++i) {
        const double d = avec ? images[i].avecMm - images[i - 1].avecMm
                              : images[i].sansMm - images[i - 1].sansMm;
        pas = std::max(pas, std::fabs(d));
    }
    return pas;
}

int Interpolation() {
    std::vector<ImageAffichee> images;
    if (!Balayage(images)) return 1;
    for (size_t i = 0; i < 24; ++i) {
        const ImageAffichee &im = images[i];
        std::printf("image : %d, fraction : %d, position : %ld\n", static_cast<int>(i), im.fraction,
                    std::lround(im.avecMm));
    }
    std::fprintf(stderr, "  pas maximal avec interpolation %.1f mm, sans %.1f mm\n",
                 PlusGrandPas(images, true), PlusGrandPas(images, false));
    return 0;
}

int Extrapolation() {
    Liaison l;
    if (!OuvreLaLiaison(l)) return 1;
    Tampon tampon;
    int vues = 0;
    std::fprintf(stderr, "  age : ms depuis la derniere pose ; positions en mm depuis le depart\n");
    Joue(l, tampon, TrameMs(kDerniereTrame) + 1300.0,
         [&vues](int, double maintenant, const Tampon &t) {
             if (t.paquets.size() < kDerniereTrame + 1) return;   // le dernier paquet n'est pas la
             double age = 0.0;
             const NkXrPose bornee = Extrapole(t, maintenant, kBorneExtrapolationMs, age);
             double ageSansBorne = 0.0;
             const NkXrPose libre = Extrapole(t, maintenant, 1e9, ageSansBorne);
             if (vues++ % 7 != 0) return;   // une ligne toutes les sept images, soit 97 ms
             std::printf("age : %.0f ms, tenue : %.0f mm, bornee : %.0f mm, sans borne : %.0f mm\n",
                         age, PositionMm(t.paquets.back().pose[MAIN_DROITE]), PositionMm(bornee),
                         PositionMm(libre));
         });
    FermeLaLiaison(l);
    return 0;
}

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

// ================================================================================================
// LA CAPTURE : les douze dernieres images de la main distante, sans puis avec interpolation.
// ================================================================================================

const int kImagesDeTrace = 12;
const NkVec3f kBleu(0.10f, 0.50f, 0.95f);

NkVec3f PositionDeLaMain(double mm, float y, float avance) {
    return NkVec3f(0.55f - avance, y, static_cast<float>(kDepartZ + mm / 1000.0));
}

// Une main fantome : un cube court le long de son axe avant, qui regarde vers -x (court, pour que
// la perspective ne fasse pas se toucher deux fantomes voisins).
void Fantome(NkRender3D *r3d, NkMeshSystem *meshes, const NkVec3f &position, float clarte) {
    const NkMat4f pose = NkMat4f::Translate(position) *
                         NkMat4f::RotationY(NkAngle::FromDeg(90.0f));
    Cube(r3d, meshes, pose, NkVec3f(0.f, 0.f, -0.04f), NkVec3f(0.06f, 0.05f, 0.10f),
         kBleu * clarte + NkVec3f(0.04f, 0.04f, 0.04f));
}

void DessineLeBanc(NkRenderer *renderer, NkICommandBuffer *cmd, const std::vector<double> &haut,
                   const std::vector<double> &bas, float aspect) {
    NkRender3D *r3d = renderer->GetRender3D();
    NkMeshSystem *meshes = renderer->GetMeshSystem();
    renderer->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = renderer->GetMaterialCollection()) {
        mc->Upload();
    }
    NkCamera3DData cd;
    cd.position = NkVec3f(-0.50f, 1.28f, 0.05f);
    cd.target = NkVec3f(0.55f, 1.15f, 0.05f);
    cd.up = NkVec3f(0.f, 1.f, 0.f);
    cd.fovY = 45.0f;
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
    Cube(r3d, meshes, monde, NkVec3f(2.4f, 1.3f, 0.f), NkVec3f(0.2f, 2.6f, 7.4f),
         NkVec3f(0.22f, 0.30f, 0.27f));
    // Une regle graduee tous les 100 mm, a 0,8 m du sol, pour lire les ecarts sur l'image.
    Cube(r3d, meshes, monde, NkVec3f(0.55f, 0.80f, 0.f), NkVec3f(0.01f, 0.01f, 1.3f),
         NkVec3f(0.85f, 0.85f, 0.80f));
    for (int i = 0; i <= 12; ++i) {
        const float grand = (i % 5 == 0) ? 0.07f : 0.035f;
        Cube(r3d, meshes, monde, NkVec3f(0.55f, 0.80f + grand / 2.0f, -0.6f + 0.1f * float(i)),
             NkVec3f(0.01f, grand, 0.008f), NkVec3f(0.95f, 0.95f, 0.90f));
    }
    // L'autre personne, derriere sa main : la tete (avec son repere) et la main gauche.
    const Paquet figure = FabriqueLePaquet(2, 0);
    const NkMat4f tete = figure.pose[TETE].ToMat4();
    Cube(r3d, meshes, tete, NkVec3f(0.f, 0.f, 0.f), NkVec3f(0.20f, 0.13f, 0.22f), kBleu);
    Cube(r3d, meshes, tete, NkVec3f(0.f, -0.005f, -0.145f), NkVec3f(0.07f, 0.06f, 0.07f),
         NkVec3f(1.0f, 0.85f, 0.10f));
    Cube(r3d, meshes, figure.pose[MAIN_GAUCHE].ToMat4(), NkVec3f(0.f, 0.f, -0.08f),
         NkVec3f(0.06f, 0.05f, 0.20f), kBleu * 0.8f + NkVec3f(0.2f, 0.2f, 0.2f));
    // La main droite : une main fantome par image affichee, de la plus ancienne (sombre) a la
    // plus recente (claire). Les ecarts entre fantomes sont les sauts que l'oeil verrait.
    for (size_t k = 0; k < haut.size(); ++k) {
        const float clarte = 0.30f + 0.70f * float(k) / float(kImagesDeTrace - 1);
        Fantome(r3d, meshes, PositionDeLaMain(haut[k], 1.32f, 0.002f * float(k)), clarte);
    }
    for (size_t k = 0; k < bas.size(); ++k) {
        const float clarte = 0.30f + 0.70f * float(k) / float(kImagesDeTrace - 1);
        Fantome(r3d, meshes, PositionDeLaMain(bas[k], 1.06f, 0.002f * float(k)), clarte);
    }
    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

int Saccade(const char *chemin) {
    std::vector<ImageAffichee> images;
    if (!Balayage(images)) {
        std::fprintf(stderr, "[Appli] balayage incomplet\n");
        return 1;
    }
    // Les douze images consecutives qui suivent l'heure affichee de 200 ms : la main est alors au
    // milieu du champ de la camera.
    size_t debut = 0;
    while (debut < images.size() && images[debut].heureMs < 200.0) ++debut;
    if (debut + kImagesDeTrace > images.size()) return 1;
    std::vector<double> haut;
    std::vector<double> bas;
    for (size_t k = debut; k < debut + kImagesDeTrace; ++k) {
        haut.push_back(images[k].sansMm);
        bas.push_back(images[k].avecMm);
    }
    const double sautSans = PlusGrandPas(images, false);
    const double pasAvec = PlusGrandPas(images, true);
    std::printf("saut maximal sans interpolation : %.0f mm, pas maximal avec : %.0f mm (sur %d "
                "images)\n", sautSans, pasAvec, static_cast<int>(images.size()));

    const uint32 largeur = 1280;
    const uint32 hauteur = 720;
    Rendu rendu;
    if (!OuvreLeRendu(rendu, largeur, hauteur)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    std::vector<uint8> pixels(static_cast<size_t>(largeur) * hauteur * 4);
    bool ecrite = false;
    if (rendu.base->BeginFrame()) {
        DessineLeBanc(rendu.scene, rendu.base->GetCmd(), haut, bas,
                      static_cast<float>(largeur) / static_cast<float>(hauteur));
        rendu.base->Present();
        rendu.base->EndFrame();
        if (rendu.cible->ReadbackPixels(pixels.data())) {
            NkImage image;
            const math::NkColor fond(20, 20, 28, 255);
            if (image.Create(largeur, kBandeau + hauteur, fond, 4)) {
                for (uint32 y = 0; y < hauteur; ++y) {
                    uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
                    std::memcpy(rangee, pixels.data() + static_cast<size_t>(y) * 4 * largeur,
                                static_cast<size_t>(4) * largeur);
                    for (uint32 x = 0; x < largeur; ++x) rangee[4 * x + 3] = 255;
                }
                // Les legendes des deux rangees et de la regle, dans la zone de la scene.
                Ecrit(image, 30, 296, "SANS INTERPOLATION", 2);
                Ecrit(image, 30, 536, "AVEC INTERPOLATION", 2);
                Ecrit(image, 30, 650, "REGLE : UN TRAIT TOUS LES 100 MM", 2);
                char ligne[300];
                std::snprintf(ligne, sizeof(ligne),
                              "MAIN DISTANTE (ID 2) : PAQUETS A 20 HZ, AFFICHAGE A 72 HZ");
                Ecrit(image, 12, 6, ligne, 3);
                std::snprintf(ligne, sizeof(ligne),
                              "HAUT, SANS INTERPOLATION : LA MAIN SAUTE TOUTES LES 50 MS "
                              "(SAUT MAXIMAL MESURE %.0f MM)", sautSans);
                Ecrit(image, 12, 36, ligne, 2);
                std::snprintf(ligne, sizeof(ligne),
                              "BAS, AVEC INTERPOLATION : UN PAS PAR IMAGE (PAS MAXIMAL MESURE %.0f "
                              "MM)", pasAvec);
                Ecrit(image, 12, 54, ligne, 2);
                std::string positions = "12 IMAGES SANS INTERPOLATION (MM) :";
                for (const double mm : haut) positions += " " + std::to_string(std::lround(mm));
                Ecrit(image, 12, 72, positions, 2);
                ecrite = image.SavePNG(chemin);
            }
        }
    }
    std::fprintf(stderr, "[Appli] capture %s : %s\n", chemin, ecrite ? "ecrite" : "ECHEC");
    FermeLeRendu(rendu);
    return ecrite ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // des fins de ligne LF, meme redirige dans un fichier
    if (argc >= 2 && std::strcmp(argv[1], "debit") == 0) return Debit();
    if (argc >= 2 && std::strcmp(argv[1], "interpolation") == 0) return Interpolation();
    if (argc >= 2 && std::strcmp(argv[1], "extrapolation") == 0) return Extrapolation();
    if (argc >= 3 && std::strcmp(argv[1], "saccade") == 0) return Saccade(argv[2]);
    std::fprintf(stderr, "usage : voir l'en-tete de banc.cpp\n");
    return 2;
}
