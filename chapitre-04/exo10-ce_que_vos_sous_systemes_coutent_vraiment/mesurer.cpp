// mesurer.cpp - le cout reel de chaque sous-systeme du renderer, mesure sur cette machine.
//
// LA SCENE : ma salle (exercices 22 a 24) : interieur de 4 m sur 4, plafond a 2.50 m, murs de
// 0.10 m, la porte et les deux fenetres, la table et ses quatre pieds, une armoire, un tabouret,
// trois objets sur la table, un soleil (direction (-0.4 ; -1 ; -0.3), intensite 3, castShadow =
// true). 18 cubes et un plan, toujours les memes, depuis la meme camera fixe.
//
// CE QUI EST MESURE : 8 configurations. Le rendu 3D seul (NK_SS_RENDER3D), puis le rendu 3D plus
// UN autre sous-systeme : SHADOW, POST_PROCESS, RENDER2D, VFX, ANIMATION, SIMULATION, GPU_CULLING.
// NK_SS_OFFSCREEN est allume partout : c'est la cible hors ecran ou l'on rend sans fenetre ; il est
// le meme dans toutes et disparait donc dans les differences. Peripherique DirectX 11 (Intel HD
// Graphics 5500), image de 1280 x 720 par defaut (--largeur, --hauteur), programme compile en
// Release (-O2). Les reglages sont ceux du prereglage NkRendererConfig::ForGame
// (NkRendererConfig.h), qualite NK_HIGH, pipeline Forward+ : ombres 2048 px sur 4 cascades avec
// PCSS et 16 echantillons ; post-traitement avec bloom (6 passes), SSAO (32 echantillons), FXAA et
// tonemap ACES. Le mode ALTERNE ajoute une 9e mesure, RENDER3D_SANS_OMBRE : le rendu 3D seul avec
// un soleil qui ne porte pas d'ombre (castShadow = false). Elle sert parce que le rendu 3D seul
// dessine deja les ombres (4 tuiles par image, voir [chauffe]), sans NK_SS_SHADOW.
//
// LE TEMPS D'UNE IMAGE va du debut de BeginFrame jusqu'a ce que le GPU ait fini cette image : apres
// EndFrame, le programme pose une requete D3D11_QUERY_EVENT et attend qu'elle soit atteinte. Sans
// cette attente, on ne mesurerait que le temps du CPU pour envoyer les commandes, pas celui du GPU
// pour les executer. 30 images de chauffe ne sont pas comptees : la premiere paie la compilation
// des nuanceurs et le chargement, et la carte d'ombre du moteur se remplit sur plusieurs images.
// Puis 400 images mesurees : le chiffre ecrit est la moyenne de ces 400 images.
//
// POURQUOI ALTERNER : lance pour une seule configuration a la fois (mode <NOM>, avant l'ajout de la
// priorite plus bas), le meme rendu 3D seul a donne, le meme soir et a 320 x 180, des moyennes de
// 5411 a 23306 us. La machine (2 coeurs, l'editeur et le navigateur ouverts, frequence du
// processeur qui varie) change d'etat d'une minute a l'autre, et ces ecarts sont plus grands que la
// plupart des couts a mesurer. Le mode ALTERNE cree donc un renderer par configuration (9), dans le
// meme processus, sur le meme peripherique, et les fait dessiner a tour de role : un tour = une
// image de chaque configuration, dans un ordre tire au hasard a chaque tour (graine fixe, donc le
// meme d'une execution a l'autre), pour qu'aucune configuration ne suive toujours la meme voisine.
// 400 tours = 400 images par configuration, prises aux memes instants : un ralentissement de la
// machine les touche toutes de la meme facon. Le programme se met aussi en priorite "au-dessus de
// la normale" (SetPriorityClass, dans main). Sans elle, sur 4 executions, la pire image montait a
// 85, 116, 188 et 193 ms (un autre programme prenait le processeur en pleine image) et les marges
// allaient de 425 a 3065 us ; avec elle, sur 3 executions, la pire image reste entre 13 et 24 ms et
// les marges entre 120 et 350 us.
//
// LE SURCOUT d'un sous-systeme = sa moyenne - la moyenne du rendu 3D seul. Comme les images vont
// par tours, c'est aussi la moyenne des 400 differences tour par tour. LA MARGE A 95 % se calcule
// par blocs : 10 blocs de 40 tours, la moyenne des differences dans chaque bloc, puis 2.262 (loi
// de Student, 9 degres de liberte) x ecart-type de ces 10 moyennes / racine de 10. Les blocs
// absorbent les ralentissements qui durent plusieurs tours ; une marge calculee image par image
// les ignore et se croit trop precise. Un surcout plus petit que sa marge ne se distingue pas du
// bruit, et le programme l'ecrit.
//
// USAGE (lancer depuis le dossier de l'executable, a cote de Resources/) :
//   mesurer ALTERNE [--largeur L --hauteur H] [--images N]
//       les 8 configurations en alternance, plus RENDER3D_SANS_OMBRE (le rendu 3D seul, soleil
//       avec castShadow = false) : les lignes de mesures.txt, puis le classement
//   mesurer <AUCUN|SHADOW|POST_PROCESS|RENDER2D|VFX|ANIMATION|SIMULATION|GPU_CULLING>
//           [--largeur L --hauteur H] [--images N]
//       une seule configuration, seule dans son processus : une ligne au format de mesures.txt
//   mesurer IMAGES <dossier> [--largeur L --hauteur H]
//       une image PNG par configuration apres la chauffe, plus RENDER3D_SANS_OMBRE, et le nombre de
//       pixels qui different du rendu 3D seul : ce que chaque sous-systeme change a l'image.
// Sur la sortie d'erreur : la mediane, le 95e centile, le minimum et le maximum des 400 images.

#define NOMINMAX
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
#include "NKRenderer/Tools/Shadow/NkVirtualShadowMaps.h"
#include "NKImage/Core/NkImage.h"

#include <d3d11.h>
#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <random>
#include <string>
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;

namespace {

const int kChauffe = 30;

struct SousSysteme {
    const char *nom;
    NkSubsystemFlags drapeau;
};
const SousSysteme kSousSystemes[] = {
    {"AUCUN", NK_SS_NONE},           {"SHADOW", NK_SS_SHADOW},
    {"POST_PROCESS", NK_SS_POST_PROCESS}, {"RENDER2D", NK_SS_RENDER2D},
    {"VFX", NK_SS_VFX},              {"ANIMATION", NK_SS_ANIMATION},
    {"SIMULATION", NK_SS_SIMULATION}, {"GPU_CULLING", NK_SS_GPU_CULLING},
};
const int kNbConfigs = int(sizeof(kSousSystemes) / sizeof(kSousSystemes[0]));

double MaintenantUs() {
    using namespace std::chrono;
    return double(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count()) / 1e3;
}

// Ce qui est commun a toutes les configurations : le peripherique, la file de commandes, la cible.
struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;    // file de commandes et cible hors ecran
    NkOffscreenTarget *cible = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    ID3D11Query *fini = nullptr;   // requete d'evenement : le GPU a-t-il fini l'image ?
    std::vector<NkRenderer *> scenes;   // un renderer par configuration mesuree
};

bool OuvreLaBase(Rendu &r, uint32 largeur, uint32 hauteur, bool relire = false) {
    NkDeviceInitInfo init{};
    init.api = NkGraphicsApi::NK_GFX_API_DX11;
    init.width = largeur;
    init.height = hauteur;
    r.device = NkDeviceFactory::CreateForApi(init.api, init);
    if (r.device == nullptr) return false;
    r.base = NkRenderer::Create(r.device, NkRendererConfig::ForMinimal(init.api, largeur, hauteur));
    if (r.base == nullptr || !r.base->Initialize()) return false;
    NkOffscreenDesc od;
    od.width = largeur;
    od.height = hauteur;
    od.hasDepth = true;
    od.hdr = false;
    od.colorFmt = NkGPUFormat::NK_RGBA8_UNORM;
    od.readable = true;
    od.readback = relire;
    od.name = "Salle";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;
    ID3D11Device *d3d = static_cast<ID3D11Device *>(r.device->GetNativeDevice());
    r.ctx = static_cast<ID3D11DeviceContext *>(r.device->GetNativeCommandQueue());
    if (d3d == nullptr || r.ctx == nullptr) return false;
    D3D11_QUERY_DESC qd{};
    qd.Query = D3D11_QUERY_EVENT;
    return SUCCEEDED(d3d->CreateQuery(&qd, &r.fini));
}

// Un renderer de scene : le rendu 3D + UN sous-systeme, qui dessine dans la cible commune.
bool AjouteUneScene(Rendu &r, uint32 largeur, uint32 hauteur, NkSubsystemFlags ajoute) {
    NkRendererConfig cfg =
        NkRendererConfig::ForGame(NkGraphicsApi::NK_GFX_API_DX11, largeur, hauteur);
    cfg.subsystems = NK_SS_RENDER3D | NK_SS_OFFSCREEN | ajoute;   // le rendu 3D + UN sous-systeme
    NkRenderer *scene = NkRenderer::Create(r.device, cfg);
    if (scene == nullptr) return false;
    r.scenes.push_back(scene);
    if (!scene->Initialize()) return false;
    scene->SetFinalColorTarget(r.base->GetTextures()->GetRHIHandle(r.cible->GetColorResult()));
    return true;
}

void FermeLeRendu(Rendu &r) {
    if (r.fini != nullptr) r.fini->Release();
    for (NkRenderer *&scene : r.scenes) NkRenderer::Destroy(scene);
    if (r.base != nullptr) NkRenderer::Destroy(r.base);
    if (r.device != nullptr) NkDeviceFactory::Destroy(r.device);
}

// Attend que le GPU ait execute tout ce qui a ete envoye avant cet appel.
void AttendLeGpu(Rendu &r) {
    r.ctx->End(r.fini);
    r.ctx->Flush();
    BOOL fait = FALSE;
    while (r.ctx->GetData(r.fini, &fait, sizeof(fait), 0) != S_OK || !fait) {
        Sleep(0);
    }
}

void Boite(NkRender3D *r3d, NkMeshSystem *meshes, const NkVec3f &centre, const NkVec3f &taille,
           const NkVec3f &teinte, bool porteOmbre) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) * NkMat4f::Scale(taille);
    const NkVec3f demi = {taille.x * 0.5f, taille.y * 0.5f, taille.z * 0.5f};
    dc.aabb = {{centre.x - demi.x, centre.y - demi.y, centre.z - demi.z},
               {centre.x + demi.x, centre.y + demi.y, centre.z + demi.z}};
    dc.castShadow = porteOmbre;
    dc.tint = teinte;
    dc.roughness = 0.85f;
    r3d->Submit(dc);
}

// Une image de la salle (la meme a chaque fois), dessinee par le renderer d'une configuration.
void DessineLaSalle(Rendu &r, NkRenderer *scene, float32 aspect, bool ombre = true) {
    NkRender3D *r3d = scene->GetRender3D();
    NkMeshSystem *meshes = scene->GetMeshSystem();
    scene->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = scene->GetMaterialCollection()) mc->Upload();
    NkCamera3DData cd;
    cd.position = {1.60f, 1.65f, 1.70f};
    cd.target = {-0.40f, 0.55f, -0.70f};
    cd.up = {0.f, 1.f, 0.f};
    cd.fovY = 70.f;
    cd.aspect = aspect;
    cd.nearPlane = 0.05f;
    cd.farPlane = 200.f;
    NkSceneContext ctx;
    ctx.camera = NkCamera3D(cd);
    r3d->SetIBLStrength(0.45f);
    NkLightDesc soleil;
    soleil.type = NkLightType::NK_DIRECTIONAL;
    soleil.direction = {-0.4f, -1.f, -0.3f};
    soleil.color = {1.f, 0.95f, 0.85f};
    soleil.intensity = 3.f;
    soleil.castShadow = ombre;
    ctx.lights.PushBack(soleil);
    r3d->BeginScene(ctx);

    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({4.2f, 1.f, 4.2f});
    sol.aabb = {{-2.1f, 0.f, -2.1f}, {2.1f, 0.f, 2.1f}};
    sol.castShadow = false;
    sol.tint = {0.55f, 0.52f, 0.48f};
    sol.roughness = 1.f;
    r3d->Submit(sol);
    const NkVec3f mur = {0.72f, 0.70f, 0.66f};
    Boite(r3d, meshes, {0.f, 2.55f, 0.f}, {4.2f, 0.10f, 4.2f}, {0.85f, 0.85f, 0.85f}, false);
    Boite(r3d, meshes, {0.f, 1.25f, -2.05f}, {4.2f, 2.50f, 0.10f}, mur, false);
    Boite(r3d, meshes, {0.f, 1.25f, 2.05f}, {4.2f, 2.50f, 0.10f}, mur, false);
    Boite(r3d, meshes, {-2.05f, 1.25f, 0.f}, {0.10f, 2.50f, 4.2f}, mur, false);
    Boite(r3d, meshes, {2.05f, 1.25f, 0.f}, {0.10f, 2.50f, 4.2f}, mur, false);
    Boite(r3d, meshes, {-0.70f, 1.00f, -2.009f}, {0.90f, 2.00f, 0.02f}, {0.45f, 0.26f, 0.12f},
          false);
    for (float32 z : {-0.90f, 0.90f}) {
        Boite(r3d, meshes, {-2.009f, 1.40f, z}, {0.02f, 1.00f, 1.20f}, {0.40f, 0.62f, 0.88f},
              false);
    }
    const NkVec3f bois = {0.55f, 0.35f, 0.20f};
    Boite(r3d, meshes, {0.20f, 0.725f, -0.40f}, {1.20f, 0.05f, 0.80f}, bois, true);
    for (float32 dx : {-0.55f, 0.55f}) {
        for (float32 dz : {-0.35f, 0.35f}) {
            Boite(r3d, meshes, {0.20f + dx, 0.35f, -0.40f + dz}, {0.05f, 0.70f, 0.05f},
                  {0.35f, 0.22f, 0.12f}, true);
        }
    }
    Boite(r3d, meshes, {1.30f, 0.90f, -1.79f}, {0.80f, 1.80f, 0.40f}, {0.30f, 0.45f, 0.35f}, true);
    Boite(r3d, meshes, {-0.90f, 0.225f, 0.30f}, {0.35f, 0.45f, 0.35f}, {0.60f, 0.50f, 0.30f}, true);
    Boite(r3d, meshes, {-0.05f, 0.85f, -0.35f}, {0.30f, 0.20f, 0.20f}, {0.85f, 0.20f, 0.15f}, true);
    Boite(r3d, meshes, {0.50f, 0.925f, -0.50f}, {0.12f, 0.35f, 0.12f}, {0.20f, 0.40f, 0.90f}, true);
    Boite(r3d, meshes, {0.25f, 0.7525f, -0.18f}, {0.21f, 0.005f, 0.297f}, {0.95f, 0.95f, 0.92f},
          true);
    if (auto *graph = scene->GetRenderGraph()) graph->Execute(r.base->GetCmd());
}

// Une image complete d'une configuration, chronometree jusqu'a la fin du travail du GPU.
bool UneImage(Rendu &r, NkRenderer *scene, float32 aspect, double &us, bool ombre = true) {
    const double t0 = MaintenantUs();
    if (!r.base->BeginFrame()) return false;
    DessineLaSalle(r, scene, aspect, ombre);
    r.base->Present();
    r.base->EndFrame();
    AttendLeGpu(r);
    us = MaintenantUs() - t0;
    return true;
}

double Moyenne(const std::vector<double> &v) {
    double somme = 0.0;
    for (double t : v) somme += t;
    return somme / double(v.size());
}

double Centile(std::vector<double> v, double q) {
    std::sort(v.begin(), v.end());
    const size_t i = std::min(v.size() - 1, size_t(q * double(v.size() - 1) + 0.5));
    return v[i];
}

std::string NomDeLigne(const SousSysteme &s) {
    return s.drapeau == NK_SS_NONE ? std::string("RENDER3D") : std::string("RENDER3D+") + s.nom;
}

void EcritLesDetails(const std::string &nom, uint32 largeur, uint32 hauteur,
                     const std::vector<double> &t) {
    std::fprintf(stderr, "[mesurer] %s, %u x %u, %zu images : moyenne %.0f us, mediane %.0f us, "
                         "95e centile %.0f us, min %.0f us, max %.0f us\n",
                 nom.c_str(), largeur, hauteur, t.size(), Moyenne(t), Centile(t, 0.5),
                 Centile(t, 0.95), Centile(t, 0.0), Centile(t, 1.0));
}

// Mode <NOM> : une seule configuration, seule dans son processus.
int MesureUne(const SousSysteme &s, uint32 largeur, uint32 hauteur, int images) {
    Rendu r;
    if (!OuvreLaBase(r, largeur, hauteur) || !AjouteUneScene(r, largeur, hauteur, s.drapeau)) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        FermeLeRendu(r);
        return 1;
    }
    const float32 aspect = float32(largeur) / float32(hauteur);
    std::vector<double> temps;
    temps.reserve(size_t(images));
    for (int i = 0; i < kChauffe + images; ++i) {
        double us = 0.0;
        if (!UneImage(r, r.scenes[0], aspect, us)) {
            std::fprintf(stderr, "image ratee\n");
            FermeLeRendu(r);
            return 1;
        }
        if (i >= kChauffe) temps.push_back(us);
    }
    FermeLeRendu(r);
    const std::string nom = NomDeLigne(s);
    std::printf("%s : %lld us\n", nom.c_str(), std::llround(Moyenne(temps)));
    EcritLesDetails(nom, largeur, hauteur, temps);
    return 0;
}

// Le nom d'une configuration du mode ALTERNE : les 8 de kSousSystemes, puis le 3D seul sans ombre.
std::string NomDeConfig(int c) {
    return c < kNbConfigs ? NomDeLigne(kSousSystemes[c]) : std::string("RENDER3D_SANS_OMBRE");
}

// Moyenne des differences tour par tour a - b, et sa marge a 95 % calculee par blocs (voir
// l'en-tete) : 10 blocs consecutifs, 2.262 x ecart-type des moyennes de bloc / racine de 10.
double EcartApparie(const std::vector<double> &a, const std::vector<double> &b, double &marge) {
    double somme = 0.0;
    for (size_t t = 0; t < a.size(); ++t) somme += a[t] - b[t];
    const double m = somme / double(a.size());
    const size_t nbBlocs = 10, parBloc = a.size() / nbBlocs;
    marge = 0.0;
    if (parBloc == 0) return m;
    double sommeBlocs = 0.0, sommeBlocs2 = 0.0;
    for (size_t k = 0; k < nbBlocs; ++k) {
        double bloc = 0.0;
        for (size_t t = k * parBloc; t < (k + 1) * parBloc; ++t) bloc += a[t] - b[t];
        bloc /= double(parBloc);
        sommeBlocs += bloc;
        sommeBlocs2 += bloc * bloc;
    }
    const double mb = sommeBlocs / double(nbBlocs);
    const double variance =
        std::max(0.0, (sommeBlocs2 - double(nbBlocs) * mb * mb) / double(nbBlocs - 1));
    marge = 2.262 * std::sqrt(variance) / std::sqrt(double(nbBlocs));
    return m;
}

// Mode ALTERNE : les 8 configurations dans le meme processus, une image chacune a tour de role,
// plus une 9e : le rendu 3D seul avec un soleil qui ne porte pas d'ombre (castShadow = false),
// pour mesurer ce que coutent les ombres que le rendu 3D seul dessine deja.
int MesureEnAlternance(uint32 largeur, uint32 hauteur, int images) {
    const int n = kNbConfigs;
    const int total = n + 1;
    Rendu r;
    bool ok = OuvreLaBase(r, largeur, hauteur);
    // 9 renderers : RENDER3D_SANS_OMBRE a le sien, construit comme celui de RENDER3D. Partager
    // celui de RENDER3D (un essai) faisait tomber certaines images de RENDER3D a 5550 us, comme
    // sans ombre, et donnait 700 us de trop a tous les surcouts.
    for (int c = 0; ok && c < total; ++c) {
        ok = AjouteUneScene(r, largeur, hauteur, c < n ? kSousSystemes[c].drapeau : NK_SS_NONE);
    }
    if (!ok) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        FermeLeRendu(r);
        return 1;
    }
    const float32 aspect = float32(largeur) / float32(hauteur);
    std::vector<std::vector<double>> temps, chauffe;
    temps.resize(size_t(total));
    chauffe.resize(size_t(total));
    for (std::vector<double> &t : temps) t.reserve(size_t(images));
    // Tuiles de la carte d'ombre que le moteur a dessinees a la derniere image de chaque config
    // (NkVirtualShadowMaps::GetRenderedSlotsCount) : le travail d'ombre a-t-il eu lieu ? Pas
    // relevees pour RENDER3D_SANS_OMBRE : le compteur y affichait 4 alors que cette image n'a
    // aucune ombre et coute pres de 3 ms de moins ; il n'est pas remis a zero quand aucune
    // lumiere ne porte d'ombre, et garde la valeur d'une image precedente.
    std::vector<int> tuiles(size_t(total), -1);
    std::mt19937 hasard(5089);   // graine fixe : le meme ordre d'une execution a l'autre
    std::vector<int> ordreDuTour(size_t(total), 0);
    std::iota(ordreDuTour.begin(), ordreDuTour.end(), 0);
    for (int tour = 0; tour < kChauffe + images; ++tour) {
        std::shuffle(ordreDuTour.begin(), ordreDuTour.end(), hasard);
        for (int k = 0; k < total; ++k) {
            const int c = ordreDuTour[size_t(k)];
            NkRenderer *scene = r.scenes[size_t(c)];
            double us = 0.0;
            if (!UneImage(r, scene, aspect, us, c < n)) {
                std::fprintf(stderr, "image ratee : %s\n", NomDeConfig(c).c_str());
                FermeLeRendu(r);
                return 1;
            }
            (tour >= kChauffe ? temps : chauffe)[size_t(c)].push_back(us);
            NkVirtualShadowMaps *vsm = scene->GetShadow();
            if (vsm != nullptr && c < n) tuiles[size_t(c)] = int(vsm->GetRenderedSlotsCount());
        }
    }
    FermeLeRendu(r);
    for (int c = 0; c < total; ++c) {
        const std::vector<double> &ch = chauffe[size_t(c)];
        const std::vector<double> suite(ch.begin() + 1, ch.end());
        std::fprintf(stderr, "[chauffe] %s : image 1 %.0f us, images 2 a %d : moyenne %.0f us ; "
                             "tuiles d'ombre dessinees par image : %d\n",
                     NomDeConfig(c).c_str(), ch[0], kChauffe, Moyenne(suite), tuiles[size_t(c)]);
    }

    // Les lignes de mesures.txt : la moyenne des 400 images de chaque configuration.
    std::vector<long long> moyenne(size_t(total), 0);
    std::printf("== mesures : %u x %u, %d images par configuration, en alternance ==\n", largeur,
                hauteur, images);
    for (int c = 0; c < total; ++c) {
        moyenne[size_t(c)] = std::llround(Moyenne(temps[size_t(c)]));
        std::printf("%s : %lld us\n", NomDeConfig(c).c_str(), moyenne[size_t(c)]);
        EcritLesDetails(NomDeConfig(c), largeur, hauteur, temps[size_t(c)]);
    }

    // Le classement des 7 sous-systemes : surcout = moyenne - moyenne du rendu 3D seul (les
    // lignes ci-dessus), et la marge a 95 % tiree des 400 differences tour par tour.
    std::vector<int> ordre;
    for (int c = 1; c < n; ++c) ordre.push_back(c);
    std::sort(ordre.begin(), ordre.end(), [&](int a, int b) {
        return moyenne[size_t(a)] > moyenne[size_t(b)];
    });
    std::printf("== classement, du plus cher au moins cher, surcout par rapport au 3D seul ==\n");
    for (size_t i = 0; i < ordre.size(); ++i) {
        const int c = ordre[i];
        double marge = 0.0;
        const double m = EcartApparie(temps[size_t(c)], temps[0], marge);
        std::printf("%zu. %s : %+lld us (marge a 95 %% : %lld us)%s\n", i + 1, kSousSystemes[c].nom,
                    moyenne[size_t(c)] - moyenne[0], std::llround(marge),
                    std::fabs(m) <= marge ? ", ne se distingue pas du bruit" : "");
    }
    double marge = 0.0;
    const double m = EcartApparie(temps[0], temps[size_t(n)], marge);
    std::printf("ombres du soleil, deja dessinees par RENDER3D : RENDER3D - RENDER3D_SANS_OMBRE = "
                "%+lld us (marge a 95 %% : %lld us)%s\n",
                moyenne[0] - moyenne[size_t(n)], std::llround(marge),
                std::fabs(m) <= marge ? ", ne se distingue pas du bruit" : "");
    return 0;
}

bool EcritLePng(const std::string &chemin, const std::vector<uint8> &pixels, uint32 largeur,
                uint32 hauteur) {
    NkImage image;
    if (!image.Create(int32(largeur), int32(hauteur), math::NkColor(0, 0, 0, 255), 4)) return false;
    for (uint32 y = 0; y < hauteur; ++y) {
        uint8 *rangee = image.RowPtr(int32(y));
        std::memcpy(rangee, pixels.data() + size_t(y) * largeur * 4, size_t(largeur) * 4);
        for (uint32 x = 0; x < largeur; ++x) rangee[4 * x + 3] = 255;
    }
    return image.SavePNG(chemin.c_str());
}

// Pixels dont au moins une composante (R, G ou B) differe de plus de 8 sur 255.
long PixelsDifferents(const std::vector<uint8> &a, const std::vector<uint8> &b) {
    long n = 0;
    for (size_t i = 0; i + 3 < a.size(); i += 4) {
        bool differe = false;
        for (size_t k = 0; k < 3; ++k) {
            differe = differe || std::abs(int(a[i + k]) - int(b[i + k])) > 8;
        }
        n += differe ? 1 : 0;
    }
    return n;
}

// Mode IMAGES : ce que chaque configuration dessine, apres la meme chauffe que les mesures.
int EnregistreLesImages(const std::string &dossier, uint32 largeur, uint32 hauteur) {
    const int n = kNbConfigs;
    Rendu r;
    bool ok = OuvreLaBase(r, largeur, hauteur, true);
    for (int c = 0; ok && c <= n; ++c) {
        ok = AjouteUneScene(r, largeur, hauteur, c < n ? kSousSystemes[c].drapeau : NK_SS_NONE);
    }
    const float32 aspect = float32(largeur) / float32(hauteur);
    const size_t taille = size_t(largeur) * hauteur * 4;
    // n images des configurations, puis une derniere : le rendu 3D seul, soleil sans ombre.
    std::vector<std::vector<uint8>> pixels;
    pixels.resize(size_t(n) + 1);
    for (int c = 0; ok && c <= n; ++c) {
        NkRenderer *scene = r.scenes[size_t(c)];
        const bool ombre = c < n;
        double us = 0.0;
        for (int i = 0; ok && i < kChauffe; ++i) ok = UneImage(r, scene, aspect, us, ombre);
        pixels[size_t(c)].assign(taille, 0);
        ok = ok && r.cible->ReadbackPixels(pixels[size_t(c)].data());
    }
    FermeLeRendu(r);
    if (!ok) {
        std::fprintf(stderr, "rendu ou relecture impossible\n");
        return 1;
    }
    std::printf("== images : %u x %u, apres %d images de chauffe chacune ==\n", largeur, hauteur,
                kChauffe);
    for (int c = 0; c <= n; ++c) {
        const std::string nom = NomDeConfig(c);
        if (!EcritLePng(dossier + "/" + nom + ".png", pixels[size_t(c)], largeur, hauteur)) {
            std::fprintf(stderr, "ecriture impossible : %s\n", nom.c_str());
            return 1;
        }
        std::printf("%s : %ld pixels sur %u differents du rendu 3D seul\n", nom.c_str(),
                    PixelsDifferents(pixels[size_t(c)], pixels[0]), largeur * hauteur);
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // fins de ligne LF, meme redirige dans un fichier
    if (argc < 2) {
        std::fprintf(stderr, "usage : voir l'en-tete de mesurer.cpp\n");
        return 2;
    }
    const bool alterne = std::strcmp(argv[1], "ALTERNE") == 0;
    const bool images_png = std::strcmp(argv[1], "IMAGES") == 0 && argc >= 3;
    const SousSysteme *choisi = nullptr;
    for (const SousSysteme &s : kSousSystemes) {
        if (std::strcmp(argv[1], s.nom) == 0) choisi = &s;
    }
    uint32 largeur = 1280, hauteur = 720;
    int images = 400;
    for (int i = images_png ? 3 : 2; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--largeur") == 0) largeur = uint32(std::atoi(argv[++i]));
        else if (std::strcmp(argv[i], "--hauteur") == 0) hauteur = uint32(std::atoi(argv[++i]));
        else if (std::strcmp(argv[i], "--images") == 0) images = std::atoi(argv[++i]);
    }
    if ((choisi == nullptr && !alterne && !images_png) || largeur < 64 || hauteur < 64 ||
        images < 1) {
        std::fprintf(stderr, "sous-systeme inconnu ou reglage invalide\n");
        return 2;
    }
    // Priorite "au-dessus de la normale" : l'editeur et le navigateur ouverts ne prennent plus le
    // processeur au milieu d'une image mesuree (sur un casque, l'application est seule devant).
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    if (alterne) return MesureEnAlternance(largeur, hauteur, images);
    if (images_png) return EnregistreLesImages(argv[2], largeur, hauteur);
    return MesureUne(*choisi, largeur, hauteur, images);
}
