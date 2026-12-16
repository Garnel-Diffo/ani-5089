// reglages.cpp : les quatre reglages de confort, proposes AVANT la premiere experience, puis
// l'experience elle-meme : une salle ou l'on se deplace avec les reglages choisis.
//
// Les quatre reglages du chapitre : le deplacement, la rotation, l'angle des crans et le
// vignettage. Ils sont choisis avant que quoi que ce soit bouge : celui qui a besoin du reglage
// est deja malade quand il le cherche dans un menu.
//
// Valeurs par defaut, les plus prudentes : TELEPORTATION, CRANS de 15 degres, vignettage MODERE.
// Le deplacement CONTINU va a 2,5 m/s, sans acceleration et sans mouvement vertical.
//
// Usage :
//   reglages [--deplacement TELEPORTATION|CONTINU] [--rotation CRANS|CONTINUE]
//            [--cran DEGRES] [--vignettage MODERE|FORT|COUPE]
//            [--sans-questions] [--sans-experience] [--journal FICHIER]
//
// Dans la fenetre : fleches haut/bas pour avancer ou reculer (en teleportation, tenir la fleche
// montre la cible, la relacher fait le saut), fleches gauche/droite pour tourner, clic gauche tenu
// pour tourner la tete, Echap pour arreter a tout moment.
//
// Windows : clang++ -std=c++17 -O2 reglages.cpp -o reglages.exe -lgdi32 -luser32
// Ailleurs, seul l'ecran des reglages est disponible.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

enum class Deplacement { TELEPORTATION, CONTINU };
enum class Rotation { CRANS, CONTINUE };
enum class Vignettage { MODERE, FORT, COUPE };

struct Reglages {
    Deplacement deplacement = Deplacement::TELEPORTATION;
    Rotation rotation = Rotation::CRANS;
    int angleDesCrans = 15;  // degres entiers, utilise seulement si la rotation est par crans
    Vignettage vignettage = Vignettage::MODERE;
};

struct Options {
    bool questions = true;
    bool experience = true;
    std::string journal;
    std::string capture;  // --capture FICHIER.bmp : une image de controle, puis on quitte
};

static const char* nomDuDeplacement(Deplacement d) {
    return d == Deplacement::TELEPORTATION ? "TELEPORTATION" : "CONTINU";
}

static const char* nomDeLaRotation(Rotation r) {
    return r == Rotation::CRANS ? "CRANS" : "CONTINUE";
}

static const char* nomDuVignettage(Vignettage v) {
    switch (v) {
        case Vignettage::MODERE: return "ACTIF MODERE";
        case Vignettage::FORT: return "ACTIF FORT";
        default: return "COUPE";
    }
}

// La ligne de la fiche : l'angle n'a de sens que si la rotation est par crans.
static std::string ligneDesReglages(const Reglages& r) {
    std::string s = std::string("Reglages choisis : deplacement ") +
                    nomDuDeplacement(r.deplacement) + ", rotation " + nomDeLaRotation(r.rotation);
    if (r.rotation == Rotation::CRANS) {
        s += " de " + std::to_string(r.angleDesCrans) + " degres";
    }
    return s + ", vignettage " + nomDuVignettage(r.vignettage);
}

// Applique un choix ecrit en toutes lettres ; faux si le choix n'existe pas.
static bool applique(Reglages& r, const std::string& option, const std::string& valeur) {
    if (option == "--deplacement" && valeur == "TELEPORTATION") {
        r.deplacement = Deplacement::TELEPORTATION;
    } else if (option == "--deplacement" && valeur == "CONTINU") {
        r.deplacement = Deplacement::CONTINU;
    } else if (option == "--rotation" && valeur == "CRANS") {
        r.rotation = Rotation::CRANS;
    } else if (option == "--rotation" && valeur == "CONTINUE") {
        r.rotation = Rotation::CONTINUE;
    } else if (option == "--cran") {
        const int angle = std::atoi(valeur.c_str());
        if (angle < 10 || angle > 90) {
            return false;
        }
        r.angleDesCrans = angle;
    } else if (option == "--vignettage" && valeur == "MODERE") {
        r.vignettage = Vignettage::MODERE;
    } else if (option == "--vignettage" && valeur == "FORT") {
        r.vignettage = Vignettage::FORT;
    } else if (option == "--vignettage" && valeur == "COUPE") {
        r.vignettage = Vignettage::COUPE;
    } else {
        return false;
    }
    return true;
}

static bool lisLaLigneDeCommande(int argc, char** argv, Reglages& r, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--sans-questions") {
            o.questions = false;
        } else if (option == "--sans-experience") {
            o.experience = false;
        } else if (i + 1 >= argc) {
            std::cerr << "il manque la valeur de " << option << "\n";
            return false;
        } else if (option == "--journal") {
            o.journal = argv[++i];
        } else if (option == "--capture") {
            o.capture = argv[++i];
        } else if (!applique(r, option, argv[++i])) {
            std::cerr << "choix inconnu : " << option << " " << argv[i] << "\n";
            return false;
        }
    }
    return true;
}

// Une question de l'ecran : Entree garde la valeur prudente, sinon la personne tape son choix.
static void demande(Reglages& r, const std::string& option, const std::string& question) {
    std::string reponse;
    while (true) {
        std::cout << question << "\n> " << std::flush;
        if (!std::getline(std::cin, reponse)) {
            return;
        }
        for (char& c : reponse) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        reponse.erase(std::remove(reponse.begin(), reponse.end(), ' '), reponse.end());
        if (reponse.empty()) {
            return;
        }
        if (reponse.size() == 1) {  // une seule lettre suffit
            const std::string mots[] = {"TELEPORTATION", "CONTINU",  "CRANS", "CONTINUE",
                                        "MODERE",        "FORT",     "COUPE"};
            for (const std::string& mot : mots) {
                if (mot[0] == reponse[0] && applique(r, option, mot)) {
                    return;
                }
            }
        }
        if (applique(r, option, reponse)) {
            return;
        }
        std::cout << "  Choix inconnu, recommence.\n";
    }
}

// L'ecran : toujours montre en premier, avant toute experience.
static void proposeLesReglages(Reglages& r, bool questions) {
    std::cout << "\n=== Reglages proposes avant la premiere experience ===\n";
    std::cout << "Entree = garder la valeur prudente. Tu peux t'arreter a tout moment (Echap).\n\n";
    if (!questions) {
        return;
    }
    demande(r, "--deplacement",
            "1. Deplacement : T = TELEPORTATION (defaut), C = CONTINU (marche a 2,5 m/s)");
    demande(r, "--rotation", "2. Rotation : C = CRANS par petits sauts (defaut), "
                             "CONTINUE = rotation lisse (taper le mot)");
    if (r.rotation == Rotation::CRANS) {
        demande(r, "--cran", "3. Angle des crans, en degres, de 10 a 90 (defaut : 15)");
    }
    demande(r, "--vignettage",
            "4. Vignettage (bords assombris en mouvement) : M = MODERE (defaut), F = FORT, "
            "C = COUPE");
}

#ifdef _WIN32

// ---------------------------------------------------------------------------------------------
// L'experience : une salle de 8 m sur 6 m vue a hauteur d'yeux, dessinee avec GDI.
// ---------------------------------------------------------------------------------------------
constexpr int kLargeur = 960;
constexpr int kHauteur = 600;
constexpr double kPi = 3.14159265358979323846;
constexpr double kYeux = 1.6;
constexpr double kVitesse = 2.5;           // m/s en deplacement continu
constexpr double kVitesseRotation = 60.0;  // degres par seconde en rotation continue
constexpr double kPasMax = 0.25;           // s : un a-coup ne doit pas teleporter
constexpr double kBond = 1.5;              // m : portee d'un saut de teleportation
constexpr double kMarge = 0.35;            // m entre la personne et un mur

struct V3 {
    double x, y, z;
};

struct Boite {
    double x0, z0, x1, z1, haut;
    COLORREF couleur;
};

struct Face {
    std::vector<V3> points;
    COLORREF couleur;
    double loin;
};

static const Boite kMeubles[] = {
    {-3.4, 0.6, -2.2, 1.4, 0.75, RGB(150, 105, 60)},  // rangee de bureaux, a gauche
    {-3.4, -1.0, -2.2, -0.2, 0.75, RGB(150, 105, 60)},
    {-3.4, -2.6, -2.2, -1.8, 0.75, RGB(150, 105, 60)},
    {2.2, 0.6, 3.4, 1.4, 0.75, RGB(150, 105, 60)},  // rangee de droite
    {2.2, -1.0, 3.4, -0.2, 0.75, RGB(150, 105, 60)},
    {3.2, -2.9, 3.9, -1.9, 1.9, RGB(95, 110, 130)},  // armoire
    {-0.6, 1.9, 0.6, 2.4, 0.9, RGB(120, 80, 50)},    // table du fond
};

struct Etat {
    double x = 0.0;
    double z = -2.0;
    double lacet = 0.0;    // corps, en degres : 0 = vers +z
    double teteL = 0.0;    // tete, par rapport au corps
    double teteT = 0.0;    // tangage de la tete
    double voile = 0.0;    // vignettage courant, 0 a 1
    bool cible = false;    // teleportation : la cible est montree
    double cibleSens = 1.0;
};

static bool libre(double x, double z) {
    if (x < -4.0 + kMarge || x > 4.0 - kMarge || z < -3.0 + kMarge || z > 3.0 - kMarge) {
        return false;
    }
    for (const Boite& b : kMeubles) {
        if (x > b.x0 - 0.2 && x < b.x1 + 0.2 && z > b.z0 - 0.2 && z < b.z1 + 0.2) {
            return false;
        }
    }
    return true;
}

// La direction du regard aplatie au sol : on ne s'enfonce pas dans le plancher.
static void avant(const Etat& e, double& dx, double& dz) {
    const double a = (e.lacet + e.teteL) * kPi / 180.0;
    dx = std::sin(a);
    dz = std::cos(a);
}

static V3 versLaCamera(const Etat& e, const V3& p) {
    const double a = (e.lacet + e.teteL) * kPi / 180.0;
    const double t = e.teteT * kPi / 180.0;
    const double x = p.x - e.x, y = p.y - kYeux, z = p.z - e.z;
    const double cx = x * std::cos(a) - z * std::sin(a);
    const double cz = x * std::sin(a) + z * std::cos(a);
    return {cx, y * std::cos(t) - cz * std::sin(t), y * std::sin(t) + cz * std::cos(t)};
}

// Coupe le polygone au plan proche, puis le projette et le remplit.
static void dessine(HDC dc, const Etat& e, const std::vector<V3>& monde, COLORREF couleur) {
    const double pres = 0.08;
    std::vector<V3> cam, coupe;
    for (const V3& p : monde) {
        cam.push_back(versLaCamera(e, p));
    }
    for (size_t i = 0; i < cam.size(); ++i) {
        const V3 a = cam[i], b = cam[(i + 1) % cam.size()];
        if (a.z >= pres) {
            coupe.push_back(a);
        }
        if ((a.z >= pres) != (b.z >= pres)) {
            const double k = (pres - a.z) / (b.z - a.z);
            coupe.push_back({a.x + k * (b.x - a.x), a.y + k * (b.y - a.y), pres});
        }
    }
    if (coupe.size() < 3) {
        return;
    }
    const double focale = kLargeur / 2.0;  // champ horizontal de 90 degres
    std::vector<POINT> ecran;
    for (const V3& p : coupe) {
        const double px = kLargeur / 2.0 + focale * p.x / p.z;
        const double py = kHauteur / 2.0 - focale * p.y / p.z;
        ecran.push_back({static_cast<LONG>(std::max(-20000.0, std::min(20000.0, px))),
                         static_cast<LONG>(std::max(-20000.0, std::min(20000.0, py)))});
    }
    SetDCBrushColor(dc, couleur);
    Polygon(dc, ecran.data(), static_cast<int>(ecran.size()));
}

static std::vector<V3> mur(double x0, double z0, double x1, double z1, double bas, double haut) {
    return {{x0, bas, z0}, {x1, bas, z1}, {x1, haut, z1}, {x0, haut, z0}};
}

static std::vector<V3> dalle(double x0, double z0, double x1, double z1, double y) {
    return {{x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}};
}

static void dessineLaSalle(HDC dc, const Etat& e) {
    // Le decor d'abord : la camera est toujours dans la salle, rien ne passe derriere les murs.
    dessine(dc, e, dalle(-4, -3, 4, 3, 0.0), RGB(176, 168, 156));
    for (int i = -3; i <= 3; ++i) {
        dessine(dc, e, dalle(i - 0.012, -3, i + 0.012, 3, 0.0), RGB(120, 112, 100));
    }
    for (int k = -2; k <= 2; ++k) {
        dessine(dc, e, dalle(-4, k - 0.012, 4, k + 0.012, 0.0), RGB(120, 112, 100));
    }
    dessine(dc, e, dalle(-4, -3, 4, 3, 3.0), RGB(232, 232, 226));
    dessine(dc, e, mur(-4, 3, 4, 3, 0, 3), RGB(214, 205, 184));    // fond
    dessine(dc, e, mur(4, -3, -4, -3, 0, 3), RGB(196, 188, 170));  // derriere
    dessine(dc, e, mur(-4, -3, -4, 3, 0, 3), RGB(184, 196, 176));  // gauche
    dessine(dc, e, mur(4, 3, 4, -3, 0, 3), RGB(180, 190, 204));    // droite
    dessine(dc, e, mur(-1.6, 2.99, 1.6, 2.99, 1.0, 2.3), RGB(40, 90, 70));     // tableau
    dessine(dc, e, mur(2.3, 2.99, 3.3, 2.99, 0.0, 2.1), RGB(110, 70, 40));     // porte
    for (double z = -2.0; z <= 1.2; z += 1.6) {
        dessine(dc, e, mur(-3.99, z, -3.99, z + 0.9, 1.0, 2.2), RGB(150, 200, 235));  // fenetres
    }
    // Puis les meubles, du plus loin au plus proche, face par face.
    std::vector<Face> faces;
    for (const Boite& b : kMeubles) {
        const COLORREF cote = RGB(GetRValue(b.couleur) * 3 / 4, GetGValue(b.couleur) * 3 / 4,
                                  GetBValue(b.couleur) * 3 / 4);
        const auto ajoute = [&](const std::vector<V3>& pts, COLORREF c) {
            V3 m{0, 0, 0};
            for (const V3& p : pts) {
                m = {m.x + p.x / 4, m.y + p.y / 4, m.z + p.z / 4};
            }
            const double dx = m.x - e.x, dy = m.y - kYeux, dz = m.z - e.z;
            faces.push_back({pts, c, dx * dx + dy * dy + dz * dz});
        };
        if (e.z < b.z0) ajoute(mur(b.x0, b.z0, b.x1, b.z0, 0, b.haut), b.couleur);
        if (e.z > b.z1) ajoute(mur(b.x0, b.z1, b.x1, b.z1, 0, b.haut), b.couleur);
        if (e.x < b.x0) ajoute(mur(b.x0, b.z0, b.x0, b.z1, 0, b.haut), cote);
        if (e.x > b.x1) ajoute(mur(b.x1, b.z0, b.x1, b.z1, 0, b.haut), cote);
        const COLORREF dessus = RGB(GetRValue(b.couleur) + 40, GetGValue(b.couleur) + 40,
                                    GetBValue(b.couleur) + 40);
        if (b.haut < kYeux) ajoute(dalle(b.x0, b.z0, b.x1, b.z1, b.haut), dessus);
    }
    std::sort(faces.begin(), faces.end(),
              [](const Face& a, const Face& b) { return a.loin > b.loin; });
    for (const Face& f : faces) {
        dessine(dc, e, f.points, f.couleur);
    }
    if (e.cible) {  // la cible du saut : verte si l'on peut y aller, rouge sinon
        double dx = 0, dz = 0;
        avant(e, dx, dz);
        const double cx = e.x + e.cibleSens * kBond * dx, cz = e.z + e.cibleSens * kBond * dz;
        dessine(dc, e, dalle(cx - 0.2, cz - 0.2, cx + 0.2, cz + 0.2, 0.01),
                libre(cx, cz) ? RGB(40, 170, 60) : RGB(200, 50, 40));
    }
}

// Le vignettage : les bords s'assombrissent, d'autant plus que la force est grande.
static void vignette(uint32_t* pixels, const std::vector<uint8_t>& masque, double force) {
    const int f = static_cast<int>(force * 256.0);
    if (f <= 0) {
        return;
    }
    for (size_t i = 0; i < masque.size(); ++i) {
        const int k = 256 - masque[i] * f / 255;
        const uint32_t p = pixels[i];
        pixels[i] = (((p & 0xFF00FF) * static_cast<uint32_t>(k) >> 8) & 0xFF00FF) |
                    (((p & 0x00FF00) * static_cast<uint32_t>(k) >> 8) & 0x00FF00);
    }
}

static std::vector<uint8_t> masqueDuVignettage() {
    std::vector<uint8_t> m(kLargeur * kHauteur);
    for (int y = 0; y < kHauteur; ++y) {
        for (int x = 0; x < kLargeur; ++x) {
            const double r = std::hypot((x - kLargeur / 2.0) / (kLargeur / 2.0),
                                        (y - kHauteur / 2.0) / (kHauteur / 2.0));
            const double k = std::max(0.0, std::min(1.0, (r - 0.45) / 0.5));
            m[static_cast<size_t>(y * kLargeur + x)] = static_cast<uint8_t>(k * 255);
        }
    }
    return m;
}

static bool gTouches[256];
static bool gFermee = false;

static LRESULT CALLBACK procedure(HWND h, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_KEYDOWN: gTouches[w & 0xFF] = true; return 0;
        case WM_KEYUP: gTouches[w & 0xFF] = false; return 0;
        case WM_KILLFOCUS:
            for (bool& t : gTouches) t = false;
            return 0;
        case WM_CLOSE: gFermee = true; return 0;
        default: return DefWindowProcA(h, message, w, l);
    }
}

struct Journal {
    std::vector<std::string> actions;
    void note(double seconde, const std::string& quoi) {
        const int s = static_cast<int>(seconde);
        actions.push_back(std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s : " +
                          quoi);
    }
};

// Un pas de simulation de dt secondes, avec les touches tenues.
static void avance(Etat& e, const Reglages& r, double dt, double t, bool (&avantT)[256],
                   Journal& j, bool& marchait, bool& tournait) {
    const auto front = [&](int k) { return gTouches[k] && !avantT[k]; };
    const auto relache = [&](int k) { return !gTouches[k] && avantT[k]; };
    bool mouvement = false;
    const double sensTour = (gTouches[VK_RIGHT] ? 1.0 : 0.0) - (gTouches[VK_LEFT] ? 1.0 : 0.0);
    if (r.rotation == Rotation::CRANS) {
        for (const int k : {VK_LEFT, VK_RIGHT}) {
            if (front(k)) {  // un appui, un cran : on relache avant le suivant
                e.lacet += (k == VK_RIGHT ? 1.0 : -1.0) * r.angleDesCrans;
                j.note(t, std::string("cran a ") + (k == VK_RIGHT ? "droite" : "gauche") + " de " +
                              std::to_string(r.angleDesCrans) + " degres");
            }
        }
    } else if (sensTour != 0.0) {
        e.lacet += sensTour * kVitesseRotation * dt;
        mouvement = true;
        if (!tournait) j.note(t, "debut d'une rotation continue");
    }
    tournait = r.rotation == Rotation::CONTINUE && sensTour != 0.0;

    double dx = 0, dz = 0;
    avant(e, dx, dz);
    const double sens = (gTouches[VK_UP] ? 1.0 : 0.0) - (gTouches[VK_DOWN] ? 1.0 : 0.0);
    if (r.deplacement == Deplacement::CONTINU) {
        const double pas = sens * kVitesse * dt;
        if (sens != 0.0) {
            if (libre(e.x + pas * dx, e.z)) e.x += pas * dx;
            if (libre(e.x, e.z + pas * dz)) e.z += pas * dz;
            mouvement = true;
            if (!marchait) j.note(t, sens > 0 ? "debut de marche en avant" : "debut de recul");
        }
        marchait = sens != 0.0;
    } else {
        if (sens != 0.0) {
            e.cible = true;
            e.cibleSens = sens;
        } else if (e.cible && (relache(VK_UP) || relache(VK_DOWN))) {
            const double cx = e.x + e.cibleSens * kBond * dx;
            const double cz = e.z + e.cibleSens * kBond * dz;
            if (libre(cx, cz)) {
                e.x = cx;
                e.z = cz;
                j.note(t, e.cibleSens > 0 ? "saut en avant" : "saut en arriere");
            }
            e.cible = false;
        }
    }
    // Le vignettage monte et redescend progressivement, seulement pendant un mouvement continu.
    const double maxi = r.vignettage == Vignettage::MODERE ? 0.65
                        : r.vignettage == Vignettage::FORT ? 0.95
                                                           : 0.0;
    const double but = mouvement ? maxi : 0.0;
    const double pasVoile = dt / 0.25;
    e.voile = e.voile < but ? std::min(but, e.voile + pasVoile) : std::max(but, e.voile - pasVoile);
    for (int k = 0; k < 256; ++k) {
        avantT[k] = gTouches[k];
    }
}

static bool enregistreBmp(const std::string& chemin, const uint32_t* pixels) {
    std::ofstream f(chemin, std::ios::binary);
    BITMAPFILEHEADER entete = {};
    BITMAPINFOHEADER info = {};
    const DWORD taille = kLargeur * kHauteur * 4;
    entete.bfType = 0x4D42;
    entete.bfOffBits = sizeof(entete) + sizeof(info);
    entete.bfSize = entete.bfOffBits + taille;
    info.biSize = sizeof(info);
    info.biWidth = kLargeur;
    info.biHeight = -kHauteur;
    info.biPlanes = 1;
    info.biBitCount = 32;
    f.write(reinterpret_cast<const char*>(&entete), sizeof(entete));
    f.write(reinterpret_cast<const char*>(&info), sizeof(info));
    f.write(reinterpret_cast<const char*>(pixels), taille);
    return static_cast<bool>(f);
}

// Ouvre la fenetre et fait vivre la salle jusqu'a Echap. Rend la duree, en secondes, ou -1.
static double faisLExperience(const Reglages& r, const Options& o, Journal& journal) {
    WNDCLASSA classe = {};
    classe.lpfnWndProc = procedure;
    classe.hInstance = GetModuleHandleA(nullptr);
    classe.hCursor = LoadCursor(nullptr, IDC_ARROW);
    classe.lpszClassName = "SalleDeConfort";
    RegisterClassA(&classe);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT cadre = {0, 0, kLargeur, kHauteur};
    AdjustWindowRect(&cadre, style, FALSE);
    HWND fenetre = CreateWindowA("SalleDeConfort", "Salle d'essai - Echap pour arreter", style,
                                 60, 40, cadre.right - cadre.left, cadre.bottom - cadre.top,
                                 nullptr, nullptr, classe.hInstance, nullptr);
    if (fenetre == nullptr) {
        return -1.0;
    }
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kLargeur;
    bmi.bmiHeader.biHeight = -kHauteur;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    void* memoire = nullptr;
    HDC ecran = GetDC(fenetre);
    HDC dc = CreateCompatibleDC(ecran);
    HBITMAP image = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &memoire, nullptr, 0);
    if (image == nullptr) {
        return -1.0;
    }
    SelectObject(dc, image);
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(NULL_PEN));
    uint32_t* pixels = static_cast<uint32_t*>(memoire);
    const std::vector<uint8_t> masque = masqueDuVignettage();
    Etat etat;
    if (!o.capture.empty()) {
        dessineLaSalle(dc, etat);
        GdiFlush();
        vignette(pixels, masque, r.vignettage == Vignettage::COUPE ? 0.0 : 0.65);
        return enregistreBmp(o.capture, pixels) ? 0.0 : -1.0;
    }
    ShowWindow(fenetre, SW_SHOW);
    SetForegroundWindow(fenetre);
    SetFocus(fenetre);

    using Horloge = std::chrono::steady_clock;
    const Horloge::time_point depart = Horloge::now();
    Horloge::time_point dernier = depart;
    bool avantT[256] = {};
    bool marchait = false, tournait = false, tenu = false;
    POINT souris = {};
    double duree = 0.0;
    while (!gFermee) {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        const Horloge::time_point maintenant = Horloge::now();
        const double dt = std::min(kPasMax,
                                   std::chrono::duration<double>(maintenant - dernier).count());
        dernier = maintenant;
        duree = std::chrono::duration<double>(maintenant - depart).count();
        if (gTouches[VK_ESCAPE]) {
            break;
        }
        // La tete : clic gauche tenu, la vue suit la souris. Tourner la tete ne rend pas malade.
        POINT p;
        GetCursorPos(&p);
        const bool clic = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0 &&
                          GetForegroundWindow() == fenetre;
        if (clic && tenu) {
            etat.teteL += (p.x - souris.x) * 0.25;
            etat.teteT = std::max(-60.0, std::min(60.0, etat.teteT - (p.y - souris.y) * 0.25));
        }
        tenu = clic;
        souris = p;
        avance(etat, r, dt, duree, avantT, journal, marchait, tournait);
        dessineLaSalle(dc, etat);
        GdiFlush();
        vignette(pixels, masque, etat.voile);
        SetBkMode(dc, TRANSPARENT);
        const char* aide = "Haut/Bas : se deplacer    Gauche/Droite : tourner    "
                           "Clic tenu : regarder    Echap : arreter quand tu veux";
        SetTextColor(dc, RGB(255, 255, 255));
        TextOutA(dc, 13, 9, aide, static_cast<int>(std::string(aide).size()));
        SetTextColor(dc, RGB(0, 0, 0));
        TextOutA(dc, 12, 8, aide, static_cast<int>(std::string(aide).size()));
        BitBlt(ecran, 0, 0, kLargeur, kHauteur, dc, 0, 0, SRCCOPY);
        Sleep(10);
    }
    DestroyWindow(fenetre);
    return duree;
}

#endif

int main(int argc, char** argv) {
    Reglages reglages;
    Options options;
    if (!lisLaLigneDeCommande(argc, argv, reglages, options)) {
        return 2;
    }
    proposeLesReglages(reglages, options.questions && options.capture.empty());
    const std::string ligne = ligneDesReglages(reglages);
    std::cout << "\n" << ligne << "\n";
    if (!options.experience) {
        return 0;
    }
#ifdef _WIN32
    if (options.questions && options.capture.empty()) {
        std::cout << "\nSi les fleches ne repondent pas, clique dans la fenetre de la salle.\n"
                  << "Appuie sur Entree pour commencer l'essai..." << std::flush;
        std::string rien;
        std::getline(std::cin, rien);
    }
    Journal journal;
    const double duree = faisLExperience(reglages, options, journal);
    if (duree < 0.0) {
        std::cerr << "impossible d'ouvrir la fenetre\n";
        return 1;
    }
    if (!options.capture.empty()) {
        return 0;
    }
    const int s = static_cast<int>(duree + 0.5);
    const std::string ligneDuree =
        "Duree de l'essai : " + std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s";
    std::cout << ligneDuree << "\n\nCe qui s'est passe, pour retrouver le moment precis :\n";
    for (const std::string& a : journal.actions) {
        std::cout << "  " << a << "\n";
    }
    if (!options.journal.empty()) {
        std::ofstream f(options.journal);
        f << ligne << "\n" << ligneDuree << "\n";
        for (const std::string& a : journal.actions) {
            f << a << "\n";
        }
    }
#else
    std::cout << "L'experience en fenetre n'est disponible que sous Windows.\n";
#endif
    return 0;
}
