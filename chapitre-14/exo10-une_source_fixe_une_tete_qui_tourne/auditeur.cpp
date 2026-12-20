// auditeur.cpp - une source fixe, une tete qui tourne, un mur qui s'interpose.
//
// Le banc du chapitre : l'auditeur est la tete du simulateur NKXR ; la source est immobile dans le
// monde, a 1,5 m a sa droite au depart. A chaque mesure, le programme fait ce que le cours
// demande :
//   1. poser la position de l'auditeur ET son orientation, avec l'AVANT et le HAUT (sans le haut,
//      l'elevation ne fonctionne pas) ;
//   2. ajouter le DECALAGE DE MONDE de la locomotion (chapitre 17) a la position lue : la tete est
//      la verite du suivi, on deplace le monde sous elle ; l'oreille doit etre au meme endroit que
//      l'oeil, decalage compris, sinon la source se retrouve ailleurs que dans l'image ;
//   3. pour l'occlusion, lancer TROIS rayons de l'auditeur vers la source (centre, haut, cote) :
//      un seul rayon ne donne que 0 ou 1000, trois en donnent quatre valeurs (0, 333, 666, 1000).
//
// Le son est rendu par le moteur audio du kit (AudioEngine) sans sortie (NULL_OUTPUT) : le melange
// est rendu dans un tampon et on lit le niveau de chaque oreille. Un gain de 1000 est le niveau du
// signal de la source, a un gain de 1, sans attenuation ni panoramique.
//
// Usage (les valeurs partent sur la sortie standard, le detail sur la sortie d'erreur) :
//   auditeur panoramique              huit lignes "lacet : 45, gauche : 104, droite : 528"
//   auditeur occlusion                huit lignes "position : 3, bloques : 2, occlusion : 666, ..."
//   auditeur passe-bas                le volume et le filtre mesures pour quatre occlusions
//   auditeur decalage                 les gains avec et sans le decalage de monde ajoute
//   auditeur capturer image.png [N]   la scene avec le mur, a la position N (3 par defaut)

#define NOMINMAX
#include "NKXR/NKXR.h"

#include "NKAudio/NkAudio.h"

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
#include <windows.h>

#include <algorithm>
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

const double kPi = 3.14159265358979323846;

// ================================================================================================
// LE BANC : la source, le decalage de monde, le mur et les trois rayons.
// ================================================================================================

// Le decalage de monde de la locomotion (chapitre 17) : le monde a glisse sous l'utilisateur.
// C'est un vecteur qui s'ajoute aux poses LUES, jamais ecrit dans le suivi.
const NkVec3f kDecalage(2.0f, 0.0f, -3.0f);

const float kDistanceSource = 1.5f;     // la source est a 1,5 m a droite de l'auditeur de depart
const float kRayonSource = 0.30f;       // les points du haut et du cote sont a 30 cm du centre

// Le mur, dans le repere de l'auditeur de depart (x vers la droite, y vers le haut, z vers
// l'arriere) : une cloison d'un metre de large, de 1,60 m de haut, a mi chemin entre l'auditeur
// et la source.
const float kMurX = 0.75f;
const float kMurDemiLargeur = 0.50f;    // sur z : de -0,5 a +0,5
const float kMurHauteur = 1.60f;
const float kMurEpaisseur = 0.10f;

// Les positions de l'auditeur pour l'occlusion : la locomotion (le decalage de monde) le deplace en
// z (le long du mur) et en y (la hauteur de ses yeux change de 50 cm, comme sur une marche).
struct PositionDeBanc {
    float dz;
    float dy;
};
const PositionDeBanc kPositions[] = {
    {-2.0f, 0.0f}, {-0.8f, 0.0f}, {0.0f, 0.0f}, {0.0f, -0.5f},
    {0.6f, -0.5f}, {0.9f, 0.0f},  {1.4f, 0.0f}, {2.0f, 0.0f},
};
const int kNombrePositions = static_cast<int>(sizeof(kPositions) / sizeof(kPositions[0]));

// L'orientation de la tete pour un lacet donne : l'avant et le haut, comme le suivi les donne.
struct Tete {
    NkVec3f position;       // position lue dans le suivi
    NkQuatf orientation;    // orientation lue dans le suivi
};

// Une orientation de tete : lacet autour de y. Le lacet positif tourne la tete vers la gauche.
NkQuatf OrientationDeLaTete(float lacetDegres) {
    const NkMat4f m = NkMat4f::RotationY(NkAngle::FromDeg(lacetDegres));
    return NkQuatf(m).Normalized();
}

// ================================================================================================
// LE SON : le moteur audio du kit, sans sortie, et le niveau de chaque oreille.
// ================================================================================================

namespace son {

using namespace nkentseu::audio;

const float kFrequenceCentrale = 440.0f;   // le ton du panoramique
const float kMinimale = 0.5f;              // distance minimale de l'attenuation en 1/d : jamais 0
const float kMaximale = 30.0f;
const double kReference = 0.8 / 1.41421356237;   // niveau (RMS) du signal : un gain de 1000

struct Voix {
    AudioHandle poignee;
    AudioSample echantillon;
};

bool Ouvre() {
    AudioEngine &ae = AudioEngine::Instance();
    if (ae.IsInitialized()) ae.Shutdown();
    AudioEngineConfig cfg;
    cfg.backend = AudioBackendType::NULL_OUTPUT;
    cfg.enableMasterLimiter = false;   // lire les niveaux tels que le moteur les calcule
    cfg.masterVolume = 1.0f;
    return ae.Initialize(cfg);
}

// Une source immobile : un ton en boucle, positionnel, a la position du monde donnee.
bool Pose(Voix &v, float frequence, const NkVec3f &position) {
    AudioEngine &ae = AudioEngine::Instance();
    v.echantillon = AudioGenerator::GenerateTone(frequence, 1.0f, WaveformType::SINE,
                                                 ae.GetSampleRate(), 0.8f);
    if (!v.echantillon.IsValid()) return false;
    VoiceParams vp;
    vp.volume = 1.0f;
    vp.looping = true;
    vp.source3d.positional = true;
    vp.source3d.position[0] = position.x;
    vp.source3d.position[1] = position.y;
    vp.source3d.position[2] = position.z;
    vp.source3d.minDistance = kMinimale;
    vp.source3d.maxDistance = kMaximale;
    vp.source3d.useDoppler = false;
    v.poignee = ae.Play(v.echantillon, vp);
    return v.poignee.IsValid();
}

// L'auditeur, comme le cours le demande, A CHAQUE MESURE : la position D'ABORD, puis l'orientation
// avec l'avant ET le haut. La position est celle du suivi plus le decalage de monde.
void PoseLAuditeur(const NkVec3f &positionLue, const NkVec3f &decalage,
                   const NkQuatf &orientation) {
    AudioEngine &ae = AudioEngine::Instance();
    const NkVec3f position = positionLue + decalage;
    const NkVec3f avant = NkXrForward(orientation);
    const NkVec3f haut = NkXrUp(orientation);
    ae.SetListenerPosition(position.x, position.y, position.z);
    ae.SetListenerOrientation(avant.x, avant.y, avant.z, haut.x, haut.y, haut.z);
}

// Niveau de chaque oreille, en milliemes du signal, apres une seconde d'echauffement.
void Mesure(const std::vector<Voix> &voix, double &gauche, double &droite) {
    AudioEngine &ae = AudioEngine::Instance();
    const int taux = ae.GetSampleRate();
    for (const Voix &v : voix) ae.SetPlaybackPosition(v.poignee, 0.f);
    std::vector<float> tampon(static_cast<size_t>(2) * static_cast<size_t>(taux));
    ae.RenderToBuffer(tampon.data(), taux, 2);   // echauffement
    ae.RenderToBuffer(tampon.data(), taux,
                      2);   // mesure : une seconde, un nombre entier de periodes
    double sg = 0.0, sd = 0.0;
    for (int i = 0; i < taux; ++i) {
        const double g = static_cast<double>(tampon[static_cast<size_t>(2 * i)]);
        const double d = static_cast<double>(tampon[static_cast<size_t>(2 * i + 1)]);
        sg += g * g;
        sd += d * d;
    }
    gauche = std::sqrt(sg / taux) / kReference * 1000.0;
    droite = std::sqrt(sd / taux) / kReference * 1000.0;
}

void Ferme() {
    AudioEngine &ae = AudioEngine::Instance();
    ae.StopAll();
    ae.Shutdown();
}

}  // namespace son

// ================================================================================================
// LA TETE : le simulateur du module NKXR, a pose fixe, pour un lacet donne.
// ================================================================================================

NkXrSession *OuvreLaSession(float lacetDegres) {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;
    desc.simulator.yawDegrees = lacetDegres;
    desc.simulator.pitchDegrees = 0.0f;
    desc.simulator.position = math::NkVec3f(0.0f, 1.5f, 0.0f);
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

// Lit la tete (position au milieu des deux yeux, orientation) apres quelques images.
bool LitLaTete(float lacetDegres, Tete &tete) {
    NkXrSession *session = OuvreLaSession(lacetDegres);
    if (session == nullptr) return false;
    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    NkXrView vues[NK_XR_EYE_COUNT];
    bool vu = false;
    for (int t = 0; t < 4 && !vu; ++t) {
        NkXrFrameState etat;
        if (!session->WaitFrame(etat) || !session->BeginFrame()) break;
        vu = etat.shouldRender && session->LocateViews(sol, etat.predictedDisplayTime, vues);
        NkXrFrameEndInfo fin;
        fin.displayTime = etat.predictedDisplayTime;
        fin.projection = nullptr;
        session->EndFrame(fin);
    }
    if (vu) {
        tete.position = (vues[0].position + vues[1].position) * 0.5f;
        tete.orientation = vues[0].orientation;
    }
    session->RequestExit();
    NkXrEvent evenement;
    while (session->PollEvent(evenement)) {
    }
    session->End();
    NkXrSession::Destroy(session);
    return vu;
}

// ================================================================================================
// L'OCCLUSION A TROIS RAYONS
// ================================================================================================

struct Boite3 {
    NkVec3f min;
    NkVec3f max;
};

// Un segment contre une boite alignee sur les axes : la methode des plans (slabs).
bool SegmentCoupe(const NkVec3f &a, const NkVec3f &b, const Boite3 &boite, float *quand = nullptr) {
    float t0 = 0.0f;
    float t1 = 1.0f;
    const float o[3] = {a.x, a.y, a.z};
    const float d[3] = {b.x - a.x, b.y - a.y, b.z - a.z};
    const float lo[3] = {boite.min.x, boite.min.y, boite.min.z};
    const float hi[3] = {boite.max.x, boite.max.y, boite.max.z};
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(d[k]) < 1e-9f) {
            if (o[k] < lo[k] || o[k] > hi[k]) return false;
            continue;
        }
        float ta = (lo[k] - o[k]) / d[k];
        float tb = (hi[k] - o[k]) / d[k];
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    if (quand != nullptr) *quand = t0;
    return true;
}

struct Occlusion {
    bool bloque[3] = {false, false, false};   // centre, haut, cote
    float quand[3] = {1.0f, 1.0f, 1.0f};      // ou chaque rayon s'arrete (0 : auditeur, 1 : source)
    int bloques = 0;
    int occlusion = 0;   // en milliemes, bloques * 1000 / 3
    int volume = 1000;   // en milliemes, volume de depart de 1000
};

// L'origine du banc : l'auditeur de depart (tete lue + decalage de monde de base).
NkVec3f OrigineDuBanc(const Tete &tete) { return tete.position + kDecalage; }

NkVec3f PositionDeLaSource(const Tete &tete) {
    return OrigineDuBanc(tete) + NkVec3f(kDistanceSource, 0.0f, 0.0f);
}

Boite3 MurDuBanc(const Tete &tete) {
    const NkVec3f o = OrigineDuBanc(tete);
    return {NkVec3f(o.x + kMurX - kMurEpaisseur / 2.0f, 0.0f, o.z - kMurDemiLargeur),
            NkVec3f(o.x + kMurX + kMurEpaisseur / 2.0f, kMurHauteur, o.z + kMurDemiLargeur)};
}

// Les trois points de la source visee : le centre, le haut, le cote.
void PointsVises(const Tete &tete, NkVec3f points[3]) {
    const NkVec3f s = PositionDeLaSource(tete);
    points[0] = s;
    points[1] = s + NkVec3f(0.0f, kRayonSource, 0.0f);
    points[2] = s + NkVec3f(0.0f, 0.0f, kRayonSource);
}

Occlusion CalculeLOcclusion(const Tete &tete, const NkVec3f &oreille) {
    Occlusion r;
    NkVec3f points[3];
    PointsVises(tete, points);
    const Boite3 mur = MurDuBanc(tete);
    for (int i = 0; i < 3; ++i) {
        r.bloque[i] = SegmentCoupe(oreille, points[i], mur, &r.quand[i]);
        if (r.bloque[i]) ++r.bloques;
    }
    r.occlusion = r.bloques * 1000 / 3;
    r.volume = 1000 * (1000 - r.occlusion) / 1000;
    return r;
}

// L'auditeur a la position k du banc : la tete lue, le decalage de base et le deplacement k.
NkVec3f DecalageDeLaPosition(int k) {
    return kDecalage + NkVec3f(0.0f, kPositions[k].dy, kPositions[k].dz);
}

// ================================================================================================
// LES MODES
// ================================================================================================

int Panoramique() {
    Tete tete0;
    if (!LitLaTete(0.0f, tete0) || !son::Ouvre()) {
        std::fprintf(stderr, "[Appli] ni tete ni moteur audio\n");
        return 1;
    }
    std::vector<son::Voix> voix(1);
    if (!son::Pose(voix[0], son::kFrequenceCentrale, PositionDeLaSource(tete0))) {
        std::fprintf(stderr, "[Appli] le moteur refuse la voix\n");
        return 1;
    }
    const NkVec3f s = PositionDeLaSource(tete0);
    std::fprintf(stderr, "source immobile en (%.2f ; %.2f ; %.2f), ", double(s.x), double(s.y),
                 double(s.z));
    std::fprintf(stderr, "decalage de monde (%.2f ; %.2f ; %.2f)\n", double(kDecalage.x),
                 double(kDecalage.y), double(kDecalage.z));
    for (int lacet = 0; lacet < 360; lacet += 45) {
        Tete tete;
        if (!LitLaTete(static_cast<float>(lacet), tete)) {
            std::fprintf(stderr, "[Appli] pas de tete a %d\n", lacet);
            return 1;
        }
        son::PoseLAuditeur(tete.position, kDecalage, tete.orientation);
        double g = 0.0, d = 0.0;
        son::Mesure(voix, g, d);
        const NkVec3f avant = NkXrForward(tete.orientation);
        const NkVec3f haut = NkXrUp(tete.orientation);
        std::fprintf(stderr, "lacet %3d : avant (%+.2f %+.2f %+.2f), haut (%+.2f %+.2f %+.2f)\n",
                     lacet,
                     double(avant.x), double(avant.y), double(avant.z), double(haut.x),
                         double(haut.y),
                     double(haut.z));
        std::printf("lacet : %d, gauche : %ld, droite : %ld\n", lacet, std::lround(g),
                    std::lround(d));
    }
    son::Ferme();
    return 0;
}

int Occlusion3() {
    Tete tete0;
    if (!LitLaTete(0.0f, tete0) || !son::Ouvre()) {
        std::fprintf(stderr, "[Appli] ni tete ni moteur audio\n");
        return 1;
    }
    std::vector<son::Voix> voix(1);
    if (!son::Pose(voix[0], son::kFrequenceCentrale, PositionDeLaSource(tete0))) return 1;
    for (int k = 0; k < kNombrePositions; ++k) {
        const NkVec3f decalage = DecalageDeLaPosition(k);
        const NkVec3f oreille = tete0.position + decalage;
        const Occlusion o = CalculeLOcclusion(tete0, oreille);
        son::PoseLAuditeur(tete0.position, decalage, tete0.orientation);
        audio::AudioEngine::Instance().SetSourceOcclusion(voix[0].poignee,
                                                          float(o.occlusion) / 1000.0f);
        double g = 0.0, d = 0.0;
        son::Mesure(voix, g, d);
        std::fprintf(stderr, "position %d : decalage (%+.2f %+.2f %+.2f), ", k + 1,
                     double(decalage.x), double(decalage.y), double(decalage.z));
        std::fprintf(stderr, "rayons centre %s haut %s cote %s, ",
                     o.bloque[0] ? "BLOQUE" : "libre", o.bloque[1] ? "BLOQUE" : "libre",
                     o.bloque[2] ? "BLOQUE" : "libre");
        std::fprintf(stderr, "niveau mesure gauche %.0f droite %.0f\n", g, d);
        std::printf("position : %d, bloques : %d, occlusion : %d, volume : %d\n", k + 1, o.bloques,
                    o.occlusion, o.volume);
    }
    son::Ferme();
    return 0;
}


// Le meme banc, mais l'orientation de l'auditeur n'est JAMAIS posee : la faute de l'exercice.
int SansOrientation() {
    Tete tete0;
    if (!LitLaTete(0.0f, tete0) || !son::Ouvre()) return 1;
    std::vector<son::Voix> voix(1);
    if (!son::Pose(voix[0], son::kFrequenceCentrale, PositionDeLaSource(tete0))) return 1;
    audio::AudioEngine &ae = audio::AudioEngine::Instance();
    for (int lacet = 0; lacet < 360; lacet += 45) {
        Tete tete;
        if (!LitLaTete(static_cast<float>(lacet), tete)) return 1;
        const NkVec3f position = tete.position + kDecalage;   // la position, seulement
        ae.SetListenerPosition(position.x, position.y, position.z);
        double g = 0.0, d = 0.0;
        son::Mesure(voix, g, d);
        std::printf("lacet : %d, gauche : %ld, droite : %ld\n", lacet, std::lround(g),
                    std::lround(d));
    }
    son::Ferme();
    return 0;
}

// Les lacets autour de 90 et de 270 : la source est dans le dos, puis en face de l'auditeur.
int LacetsVoisins() {
    Tete tete0;
    if (!LitLaTete(0.0f, tete0) || !son::Ouvre()) return 1;
    std::vector<son::Voix> voix(1);
    if (!son::Pose(voix[0], son::kFrequenceCentrale, PositionDeLaSource(tete0))) return 1;
    const int lacets[] = {80, 85, 89, 90, 91, 95, 100, 260, 265, 269, 270, 271, 275, 280};
    for (int lacet : lacets) {
        Tete tete;
        if (!LitLaTete(static_cast<float>(lacet), tete)) return 1;
        son::PoseLAuditeur(tete.position, kDecalage, tete.orientation);
        double g = 0.0, d = 0.0;
        son::Mesure(voix, g, d);
        std::printf("lacet : %d, gauche : %ld, droite : %ld\n", lacet, std::lround(g),
                    std::lround(d));
    }
    son::Ferme();
    return 0;
}

// Le passe-bas de l'occlusion : un ton grave et un ton aigu, meme source, quatre occlusions.
int PasseBas() {
    Tete tete0;
    if (!LitLaTete(0.0f, tete0)) return 1;
    const int occlusions[] = {0, 333, 666, 1000};
    const float tons[2] = {200.0f, 4000.0f};
    double niveau[2][4] = {};
    for (int t = 0; t < 2; ++t) {
        if (!son::Ouvre()) return 1;
        std::vector<son::Voix> voix(1);
        if (!son::Pose(voix[0], tons[t], PositionDeLaSource(tete0))) return 1;
        son::PoseLAuditeur(tete0.position, kDecalage, tete0.orientation);
        for (int o = 0; o < 4; ++o) {
            audio::AudioEngine::Instance().SetSourceOcclusion(voix[0].poignee,
                                                              float(occlusions[o]) / 1000.0f);
            double g = 0.0, d = 0.0;
            son::Mesure(voix, g, d);
            niveau[t][o] = std::sqrt(g * g + d * d);
        }
        son::Ferme();
    }
    std::printf("occlusion  volume=1000-occ  grave 200 Hz  aigu 4000 Hz  ");
    std::printf("grave/ref  aigu/ref  aigu/grave\n");
    for (int o = 0; o < 4; ++o) {
        std::printf("%9d  %13d  %12.0f  %12.0f  %9.3f  %8.3f  %10.3f\n", occlusions[o],
                    1000 - occlusions[o], niveau[0][o], niveau[1][o],
                    niveau[0][o] / niveau[0][0], niveau[1][o] / niveau[1][0],
                    niveau[0][o] > 0.0 ? niveau[1][o] / niveau[0][o] : 0.0);
    }
    return 0;
}

// Les gains avec et sans le decalage de monde ajoute a la position de l'auditeur.
int Decalage() {
    Tete tete0;
    if (!LitLaTete(0.0f, tete0) || !son::Ouvre()) return 1;
    std::vector<son::Voix> voix(1);
    if (!son::Pose(voix[0], son::kFrequenceCentrale, PositionDeLaSource(tete0))) return 1;
    for (int ajoute = 1; ajoute >= 0; --ajoute) {
        son::PoseLAuditeur(tete0.position, ajoute ? kDecalage : NkVec3f(0.0f, 0.0f, 0.0f),
                           tete0.orientation);
        double g = 0.0, d = 0.0;
        son::Mesure(voix, g, d);
        std::printf("decalage %s : gauche %ld, droite %ld\n", ajoute ? "ajoute " : "oublie ",
                    std::lround(g),
                    std::lround(d));
    }
    son::Ferme();
    return 0;
}

// ================================================================================================
// LA CAPTURE : la scene avec le mur, vue de dessus et de cote, les trois rayons colores.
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
    od.name = "Banc";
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

// Un segment de a vers b : un fin parallelepipede dont l'axe -z est dirige de a vers b.
void Segment(NkRender3D *r3d, NkMeshSystem *meshes, const NkVec3f &a, const NkVec3f &b,
             float epaisseur,
             const NkVec3f &teinte) {
    const NkVec3f v = b - a;
    const float longueur = v.Len();
    if (longueur < 1e-5f) return;
    const NkVec3f n = v * (1.0f / longueur);
    const float lacet = static_cast<float>(std::atan2(-double(n.x), -double(n.z)) * 180.0 / kPi);
    const float tangage =
        static_cast<float>(std::asin(std::max(-1.0, std::min(1.0, double(n.y)))) * 180.0 / kPi);
    const NkMat4f pose = NkMat4f::Translate(a) * NkMat4f::RotationY(NkAngle::FromDeg(lacet)) *
                         NkMat4f::RotationX(NkAngle::FromDeg(tangage));
    Cube(r3d, meshes, pose, NkVec3f(0.f, 0.f, -longueur / 2.0f), NkVec3f(epaisseur, epaisseur,
                                                                         longueur),
         teinte);
}

void DessineLeBanc(NkRenderer *renderer, NkICommandBuffer *cmd, const Tete &tete0, int k,
                   float aspect) {
    NkRender3D *r3d = renderer->GetRender3D();
    NkMeshSystem *meshes = renderer->GetMeshSystem();
    renderer->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = renderer->GetMaterialCollection()) {
        mc->Upload();
    }
    const NkVec3f o = OrigineDuBanc(tete0);
    NkCamera3DData cd;
    cd.position = o + NkVec3f(-0.9f, 2.3f, 2.9f);
    cd.target = o + NkVec3f(0.8f, 0.7f, -0.1f);
    cd.up = NkVec3f(0.f, 1.f, 0.f);
    cd.fovY = 42.0f;
    cd.aspect = aspect;
    cd.nearPlane = 0.1f;
    cd.farPlane = 100.f;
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
    sol.transform = NkMat4f::Translate(NkVec3f(o.x, 0.f, o.z)) * NkMat4f::Scale({14.f, 1.f, 14.f});
    sol.aabb = {{-20.f, -1.f, -20.f}, {20.f, 1.f, 20.f}};
    sol.castShadow = false;
    sol.tint = {0.34f, 0.33f, 0.31f};
    sol.metallic = 0.f;
    sol.roughness = 1.f;
    r3d->Submit(sol);
    // Un repere au sol : une ligne par metre autour de l'auditeur de depart.
    for (int i = -3; i <= 4; ++i) {
        Cube(r3d, meshes, monde, NkVec3f(o.x + float(i), 0.004f, o.z), NkVec3f(0.02f, 0.008f, 7.0f),
             NkVec3f(0.55f, 0.55f, 0.52f));
        Cube(r3d, meshes, monde, NkVec3f(o.x + 0.5f, 0.004f, o.z + float(i)), NkVec3f(8.0f, 0.008f,
                                                                                      0.02f),
             NkVec3f(0.55f, 0.55f, 0.52f));
    }

    // Le mur : une cloison de 1 m de large et 1,60 m de haut, a mi chemin.
    const Boite3 mur = MurDuBanc(tete0);
    Cube(r3d, meshes, monde, (mur.min + mur.max) * 0.5f, mur.max - mur.min, NkVec3f(0.80f, 0.78f,
                                                                                    0.72f));

    // La source : un cube rouge, et ses trois points vises en jaune.
    const NkVec3f s = PositionDeLaSource(tete0);
    Cube(r3d, meshes, monde, s, NkVec3f(0.16f, 0.16f, 0.16f), NkVec3f(0.90f, 0.15f, 0.12f));
    NkVec3f cibles[3];
    PointsVises(tete0, cibles);
    for (int i = 0; i < 3; ++i) {
        Cube(r3d, meshes, monde, cibles[i], NkVec3f(0.05f, 0.05f, 0.05f), NkVec3f(1.0f, 0.85f,
                                                                                  0.1f));
    }

    // L'auditeur a la position k : une tete bleue, son avant (nez jaune) et son haut (vert).
    const NkVec3f oreille = tete0.position + DecalageDeLaPosition(k);
    const NkVec3f avant = NkXrForward(tete0.orientation);
    const NkVec3f haut = NkXrUp(tete0.orientation);
    Cube(r3d, meshes, monde, oreille, NkVec3f(0.20f, 0.24f, 0.20f), NkVec3f(0.15f, 0.35f, 0.85f));
    Cube(r3d, meshes, monde, oreille + avant * 0.16f, NkVec3f(0.07f, 0.07f, 0.07f),
         NkVec3f(1.0f, 0.85f, 0.1f));
    Cube(r3d, meshes, monde, oreille + haut * 0.19f, NkVec3f(0.05f, 0.08f, 0.05f),
         NkVec3f(0.15f, 0.8f, 0.3f));

    // Les trois rayons : verts s'ils passent, rouges s'ils sont bloques (arretes au mur).
    const Occlusion occ = CalculeLOcclusion(tete0, oreille);
    for (int i = 0; i < 3; ++i) {
        const NkVec3f arret = oreille + (cibles[i] - oreille) * occ.quand[i];
        const NkVec3f fin = occ.bloque[i] ? arret : cibles[i];
        Segment(r3d, meshes, oreille, fin, 0.018f,
                occ.bloque[i] ? NkVec3f(0.95f, 0.1f, 0.1f) : NkVec3f(0.1f, 0.85f, 0.25f));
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

int Capturer(const char *chemin, int k) {
    if (k < 1 || k > kNombrePositions) return 2;
    --k;
    Tete tete0;
    if (!LitLaTete(0.0f, tete0)) {
        std::fprintf(stderr, "[Appli] pas de tete\n");
        return 1;
    }
    const uint32 largeur = 1280;
    const uint32 hauteur = 720;
    Rendu rendu;
    if (!OuvreLeRendu(rendu, largeur, hauteur)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    std::vector<uint8> pixels(static_cast<size_t>(largeur) * hauteur * 4);
    bool rendue = rendu.base->BeginFrame();
    if (rendue) {
        DessineLeBanc(rendu.scene, rendu.base->GetCmd(), tete0, k, float(largeur) / float(hauteur));
        rendu.base->Present();
        rendu.base->EndFrame();
        rendue = rendu.cible->ReadbackPixels(pixels.data());
    }
    bool ecrite = false;
    if (rendue) {
        const NkVec3f oreille = tete0.position + DecalageDeLaPosition(k);
        const Occlusion occ = CalculeLOcclusion(tete0, oreille);
        const NkVec3f avant = NkXrForward(tete0.orientation);
        const NkVec3f haut = NkXrUp(tete0.orientation);
        NkImage image;
        const math::NkColor fond(20, 20, 28, 255);
        if (image.Create(largeur, kBandeau + hauteur, fond, 4)) {
            for (uint32 y = 0; y < hauteur; ++y) {
                uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
                std::memcpy(rangee, pixels.data() + static_cast<size_t>(y) * 4 * largeur,
                            static_cast<size_t>(4) * largeur);
                for (uint32 x = 0; x < largeur; ++x) rangee[4 * x + 3] = 255;
            }
            char a[200], b[200], c[200];
            std::snprintf(a, sizeof(a),
                          "POSITION %d : 3 RAYONS, BLOQUES %d, OCCLUSION %d, VOLUME %d", k + 1,
                          occ.bloques, occ.occlusion, occ.volume);
            std::snprintf(b, sizeof(b), "CENTRE %s, HAUT %s, COTE %s : MUR DE %.1f M DE HAUT",
                          occ.bloque[0] ? "BLOQUE" : "LIBRE", occ.bloque[1] ? "BLOQUE" : "LIBRE",
                          occ.bloque[2] ? "BLOQUE" : "LIBRE", double(kMurHauteur));
            const NkVec3f dec = DecalageDeLaPosition(k);
            std::snprintf(c, sizeof(c),
                          "AUDITEUR : AVANT (%.0f, %.0f, %.0f) HAUT (%.0f, %.0f, %.0f) + "
                          "DECALAGE DE MONDE (%.1f, %.1f, %.1f)", double(avant.x), double(avant.y),
                          double(avant.z), double(haut.x), double(haut.y), double(haut.z),
                          double(dec.x), double(dec.y), double(dec.z));
            Ecrit(image, 12, 8, a, 3);
            Ecrit(image, 12, 38, b, 3);
            Ecrit(image, 12, 68, c, 2);
            ecrite = image.SavePNG(chemin);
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
    if (argc >= 2 && std::strcmp(argv[1], "panoramique") == 0) return Panoramique();
    if (argc >= 2 && std::strcmp(argv[1], "occlusion") == 0) return Occlusion3();
    if (argc >= 2 && std::strcmp(argv[1], "sans-orientation") == 0) return SansOrientation();
    if (argc >= 2 && std::strcmp(argv[1], "lacets-voisins") == 0) return LacetsVoisins();
    if (argc >= 2 && std::strcmp(argv[1], "passe-bas") == 0) return PasseBas();
    if (argc >= 2 && std::strcmp(argv[1], "decalage") == 0) return Decalage();
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0) {
        return Capturer(argv[2], argc >= 4 ? std::atoi(argv[3]) : 3);
    }
    std::fprintf(stderr, "usage : voir l'en-tete de auditeur.cpp\n");
    return 2;
}
