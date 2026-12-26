// Exo 8 : se trouver sans adresse IP.
//
// Decouverte par diffusion sur le reseau local : chaque hote emet toutes les secondes une petite
// balise (son identite et son port de jeu) ; le client ecoute ces balises, les dedoublonne, garde
// l'age de la derniere balise de chaque hote et retire ceux qui se taisent.
//
// Quatre decisions :
//   - DEUX PORTS : kPortBalise (7778) pour les balises et les sondes, le port de jeu (7777 par
//     defaut) pour le jeu. Sinon il faudrait distinguer les deux sortes de paquet.
//   - SOCKET NON BLOQUANT : un recvfrom bloquant arreterait la boucle jusqu'a l'arrivee d'un
//     paquet, ce qui est inacceptable avec un budget de onze millisecondes par image.
//   - L'AGE : chaque hote connu porte l'instant de sa derniere balise ; on le retire quand son age
//     depasse la peremption. En reseau, personne ne dit qu'il est parti.
//   - UNE SAISIE D'ADRESSE EN SECOURS : si le reseau ne diffuse pas (pare-feu, deux sous-reseaux),
//     on tape l'adresse de l'hote ; le programme lui envoie une SONDE directe et l'hote repond
//     par sa balise, sans diffusion.
//
// Compilation (Windows) : clang++ -std=c++17 decouverte.cpp -o decouverte -lws2_32
//                (autres systemes) : clang++ -std=c++17 decouverte.cpp -o decouverte -pthread
// Exemples (trois fenetres, ou trois machines) :
//   decouverte --nom machine-a --duree 20 --liste liste.txt
//   decouverte --nom machine-b --port-jeu 7777
//   decouverte --nom machine-d --adresse 127.0.0.2 --sans-diffusion   (hote qu'on saisit a la main)
// Les adresses 127.0.0.x servent a essayer sur UNE machine : une adresse par instance.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using Prise = SOCKET;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using Prise = int;
#endif

namespace {

const int kPortBalise = 7778;            // balises et sondes
const int kPortJeuDefaut = 7777;         // le jeu lui-meme : un AUTRE port
const long long kPeriodeBaliseMs = 1000; // une balise par seconde
const long long kPeremptionMs = 3000;    // trois secondes sans balise : l'hote est parti
const long long kBudgetImageMs = 11;     // le budget d'une image de casque
const int kMaxParTour = 64;              // paquets lus au plus par tour de boucle

// ----------------------------------------------------------------------------------------------
// Le reseau : une fine couche portable (Winsock sous Windows, sockets BSD ailleurs).
// ----------------------------------------------------------------------------------------------
namespace reseau {

const Prise kInvalide =
#ifdef _WIN32
    INVALID_SOCKET;
#else
    -1;
#endif

bool Demarre() {
#ifdef _WIN32
    WSADATA donnees;
    return WSAStartup(MAKEWORD(2, 2), &donnees) == 0;
#else
    return true;
#endif
}

void Arrete() {
#ifdef _WIN32
    WSACleanup();
#endif
}

void Ferme(Prise p) {
#ifdef _WIN32
    closesocket(p);
#else
    close(p);
#endif
}

// Le socket ne bloque jamais : recvfrom rend tout de suite, avec ou sans paquet.
bool NonBloquant(Prise p) {
#ifdef _WIN32
    u_long un = 1;
    return ioctlsocket(p, static_cast<long>(FIONBIO), &un) == 0;
#else
    const int drapeaux = fcntl(p, F_GETFL, 0);
    return drapeaux >= 0 && fcntl(p, F_SETFL, drapeaux | O_NONBLOCK) == 0;
#endif
}

bool Adresse(const std::string &texte, int port, sockaddr_in &sortie) {
    std::memset(&sortie, 0, sizeof(sortie));
    sortie.sin_family = AF_INET;
    sortie.sin_port = htons(static_cast<unsigned short>(port));
    return inet_pton(AF_INET, texte.c_str(), &sortie.sin_addr) == 1;
}

// Ouvre un socket UDP non bloquant, lie a (adresseLocale, port). Port 0 : le systeme choisit.
// Plusieurs programmes peuvent ecouter le meme port de balise sur une machine (essais).
Prise Ouvre(const std::string &adresseLocale, int port) {
    const Prise p = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (p == kInvalide) {
        return kInvalide;
    }
    const int oui = 1;
    setsockopt(p, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&oui), sizeof(oui));
#ifdef SO_REUSEPORT
    setsockopt(p, SOL_SOCKET, SO_REUSEPORT, reinterpret_cast<const char *>(&oui), sizeof(oui));
#endif
    setsockopt(p, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&oui), sizeof(oui));
#ifdef _WIN32
    // Sans cela, une sonde envoyee a une adresse muette fait echouer le recvfrom suivant.
    DWORD octets = 0;
    BOOL faux = FALSE;
    WSAIoctl(p, static_cast<DWORD>(0x9800000C), &faux, sizeof(faux), nullptr, 0, &octets, nullptr,
             nullptr);
#endif
    sockaddr_in local;
    if (!Adresse(adresseLocale, port, local) ||
        bind(p, reinterpret_cast<const sockaddr *>(&local), sizeof(local)) != 0 ||
        !NonBloquant(p)) {
        Ferme(p);
        return kInvalide;
    }
    return p;
}

bool Envoie(Prise p, const std::string &adresse, int port, const std::string &texte) {
    sockaddr_in cible;
    if (!Adresse(adresse, port, cible)) {
        return false;
    }
    const auto envoye = sendto(p, texte.data(), static_cast<int>(texte.size()), 0,
                               reinterpret_cast<const sockaddr *>(&cible), sizeof(cible));
    return envoye == static_cast<decltype(envoye)>(texte.size());
}

// Lit au plus un paquet SANS ATTENDRE. Rend vrai s'il y en avait un.
bool Recoit(Prise p, std::string &texte, std::string &adresse, int &port) {
    char tampon[512];
    sockaddr_in source;
#ifdef _WIN32
    int taille = static_cast<int>(sizeof(source));
#else
    socklen_t taille = sizeof(source);
#endif
    const auto lus = recvfrom(p, tampon, sizeof(tampon) - 1, 0,
                              reinterpret_cast<sockaddr *>(&source), &taille);
    if (lus <= 0) {
        return false;   // rien a lire (ou erreur transitoire) : on revient a la boucle
    }
    texte.assign(tampon, static_cast<std::size_t>(lus));
    char ip[INET_ADDRSTRLEN] = {0};
    inet_ntop(AF_INET, &source.sin_addr, ip, sizeof(ip));
    adresse = ip;
    port = ntohs(source.sin_port);
    return true;
}

}  // namespace reseau

// ----------------------------------------------------------------------------------------------
// L'annuaire : les hotes visibles, dedoublonnes, avec l'instant de leur derniere balise.
// ----------------------------------------------------------------------------------------------
struct Hote {
    std::string nom;
    std::string adresse;
    int port = 0;
    long long dernier = 0;   // instant de la DERNIERE balise (ms), pas de la premiere
};

class Annuaire {
public:
    // Dedoublonnage : une adresse et un port de jeu ne font qu'une ligne, quel que soit le nombre
    // de balises recues. Rend vrai si l'hote est nouveau.
    bool Balise(const std::string &adresse, const std::string &nom, int port,
                long long maintenant) {
        Hote &h = hotes_[adresse + ":" + std::to_string(port)];
        const bool nouveau = h.adresse.empty();
        h.adresse = adresse;
        h.nom = nom;
        h.port = port;
        h.dernier = maintenant;
        return nouveau;
    }

    // Retire les hotes dont l'age depasse la peremption : personne ne dit qu'il est parti.
    std::vector<Hote> Purge(long long maintenant) {
        std::vector<Hote> partis;
        for (auto it = hotes_.begin(); it != hotes_.end();) {
            if (maintenant - it->second.dernier > kPeremptionMs) {
                partis.push_back(it->second);
                it = hotes_.erase(it);
            } else {
                ++it;
            }
        }
        return partis;
    }

    std::vector<Hote> Liste() const {
        std::vector<Hote> liste;
        for (const auto &paire : hotes_) {
            liste.push_back(paire.second);
        }
        return liste;
    }

private:
    std::map<std::string, Hote> hotes_;
};

long long Maintenant() {
    static const auto depart = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - depart).count();
}

std::string Temps(long long ms) {
    char t[32];
    std::snprintf(t, sizeof(t), "[%6.1f s]", static_cast<double>(ms) / 1000.0);
    return t;
}

// La ligne d'un hote, dans la forme demandee : hote : machine-b, port : 7777, age : 400
std::string Ligne(const Hote &h, long long maintenant) {
    return "hote : " + h.nom + ", port : " + std::to_string(h.port) +
           ", age : " + std::to_string(maintenant - h.dernier);
}

// ----------------------------------------------------------------------------------------------
// Le clavier : un fil lit les lignes tapees, la boucle ne les attend jamais.
// ----------------------------------------------------------------------------------------------
std::mutex gVerrou;
std::deque<std::string> gLignes;
std::atomic<bool> gQuitter(false);

void LitLeClavier() {
    std::string ligne;
    while (std::getline(std::cin, ligne)) {
        while (!ligne.empty() && (ligne.back() == '\r' || ligne.back() == ' ')) {
            ligne.pop_back();
        }
        if (ligne.empty()) {
            continue;
        }
        if (ligne == "q") {
            gQuitter = true;
            return;
        }
        std::lock_guard<std::mutex> garde(gVerrou);
        gLignes.push_back(ligne);
    }
}

bool PrendUneLigne(std::string &ligne) {
    std::lock_guard<std::mutex> garde(gVerrou);
    if (gLignes.empty()) {
        return false;
    }
    ligne = gLignes.front();
    gLignes.pop_front();
    return true;
}

// ----------------------------------------------------------------------------------------------
// Le programme.
// ----------------------------------------------------------------------------------------------
struct Options {
    std::string nom = "machine-a";
    std::string adresseLocale = "0.0.0.0";
    std::string fichierListe;
    std::vector<std::string> manuels;
    int portJeu = kPortJeuDefaut;
    long long dureeMs = 10000;
    bool diffuse = true;
    bool clavier = true;
};

bool Lit(int argc, char **argv, Options &o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool suite = i + 1 < argc;
        if (a == "--nom" && suite) {
            o.nom = argv[++i];
        } else if (a == "--port-jeu" && suite) {
            o.portJeu = std::atoi(argv[++i]);
        } else if (a == "--adresse" && suite) {
            o.adresseLocale = argv[++i];
        } else if (a == "--duree" && suite) {
            o.dureeMs = static_cast<long long>(std::atof(argv[++i]) * 1000.0);
        } else if (a == "--liste" && suite) {
            o.fichierListe = argv[++i];
        } else if (a == "--manuel" && suite) {
            o.manuels.push_back(argv[++i]);
        } else if (a == "--sans-diffusion") {
            o.diffuse = false;
        } else if (a == "--sans-clavier") {
            o.clavier = false;
        } else {
            std::fprintf(stderr, "option inconnue ou incomplete : %s\n", a.c_str());
            return false;
        }
    }
    return o.portJeu > 0 && o.portJeu != kPortBalise && o.portJeu < 65536;
}

class Decouverte {
public:
    explicit Decouverte(const Options &o) : options_(o) {
        std::random_device alea;
        identite_ = static_cast<long long>(alea() % 900000000u) + 100000000;   // 9 chiffres
    }

    bool Ouvre() {
        ecoute_ = reseau::Ouvre(options_.adresseLocale, kPortBalise);
        emission_ = reseau::Ouvre(options_.adresseLocale, 0);
        if (ecoute_ == reseau::kInvalide || emission_ == reseau::kInvalide) {
            std::fprintf(stderr, "impossible d'ouvrir les sockets sur %s\n",
                         options_.adresseLocale.c_str());
            return false;
        }
        return true;
    }

    void Ferme() {
        if (ecoute_ != reseau::kInvalide) {
            reseau::Ferme(ecoute_);
        }
        if (emission_ != reseau::kInvalide) {
            reseau::Ferme(emission_);
        }
    }

    int Tourne();

private:
    std::string Balise() const {
        return "BALISE " + std::to_string(identite_) + " " + options_.nom + " " +
               std::to_string(options_.portJeu);
    }
    void Traite(const std::string &texte, const std::string &adresse, int portSource,
                long long maintenant);
    void SaisieManuelle(const std::string &texte, long long maintenant);
    void AfficheLaListe(long long maintenant) const;
    void EcritLaListe(long long maintenant) const;

    Options options_;
    long long identite_ = 0;
    Prise ecoute_ = reseau::kInvalide;
    Prise emission_ = reseau::kInvalide;
    Annuaire annuaire_;
    std::vector<std::string> manuels_;   // adresses saisies a la main : sondees chaque seconde
    std::map<std::string, long long> premiereSonde_;
    std::map<std::string, bool> repondu_;
};

void Decouverte::Traite(const std::string &texte, const std::string &adresse, int portSource,
                        long long maintenant) {
    char mot[16] = {0};
    long long id = 0;
    char nom[64] = {0};
    int portJeu = 0;
    if (std::sscanf(texte.c_str(), "%15s %lld", mot, &id) < 2 || id == identite_) {
        return;   // pas pour nous, ou notre propre balise : on ne se liste pas soi-meme
    }
    if (std::strcmp(mot, "SONDE") == 0) {
        // Une sonde directe : on repond par notre balise, a celui qui l'a envoyee.
        reseau::Envoie(emission_, adresse, portSource, Balise());
        return;
    }
    if (std::strcmp(mot, "BALISE") == 0 &&
        std::sscanf(texte.c_str(), "%*s %*d %63s %d", nom, &portJeu) == 2 && portJeu > 0) {
        if (annuaire_.Balise(adresse, nom, portJeu, maintenant)) {
            std::printf("%s hote apparu : %s (%s, port %d)\n", Temps(maintenant).c_str(), nom,
                        adresse.c_str(), portJeu);
        }
        repondu_[adresse] = true;
    }
}

void Decouverte::SaisieManuelle(const std::string &texte, long long maintenant) {
    sockaddr_in verif;
    if (!reseau::Adresse(texte, kPortBalise, verif)) {
        std::printf("%s adresse invalide : \"%s\" (attendu : quatre nombres, ex. 192.168.1.20)\n",
                    Temps(maintenant).c_str(), texte.c_str());
        return;
    }
    for (const std::string &deja : manuels_) {
        if (deja == texte) {
            return;
        }
    }
    manuels_.push_back(texte);
    premiereSonde_[texte] = maintenant;
    reseau::Envoie(emission_, texte, kPortBalise, "SONDE " + std::to_string(identite_));
    std::printf("%s saisie manuelle : sonde envoyee a %s (port %d)\n", Temps(maintenant).c_str(),
                texte.c_str(), kPortBalise);
}

void Decouverte::AfficheLaListe(long long maintenant) const {
    const std::vector<Hote> liste = annuaire_.Liste();
    std::printf("%s %d hote(s) visible(s)\n", Temps(maintenant).c_str(),
                static_cast<int>(liste.size()));
    for (const Hote &h : liste) {
        std::printf("    %s   (%s)\n", Ligne(h, maintenant).c_str(), h.adresse.c_str());
    }
}

void Decouverte::EcritLaListe(long long maintenant) const {
    if (options_.fichierListe.empty()) {
        return;
    }
    std::FILE *f = std::fopen(options_.fichierListe.c_str(), "wb");
    if (f == nullptr) {
        std::fprintf(stderr, "impossible d'ecrire %s\n", options_.fichierListe.c_str());
        return;
    }
    for (const Hote &h : annuaire_.Liste()) {
        std::fprintf(f, "%s\n", Ligne(h, maintenant).c_str());
    }
    std::fclose(f);
}

int Decouverte::Tourne() {
    std::printf("%s %s : identite %lld, port de balise %d, port de jeu %d%s\n",
                Temps(0).c_str(), options_.nom.c_str(), identite_, kPortBalise, options_.portJeu,
                options_.diffuse ? "" : ", SANS diffusion (on me trouve par saisie manuelle)");
    if (options_.clavier) {
        std::printf("Saisie manuelle de secours : tapez l'adresse d'un hote puis Entree "
                    "(q pour quitter).\n");
    }
    std::fflush(stdout);

    for (const std::string &m : options_.manuels) {
        SaisieManuelle(m, Maintenant());
    }

    long long prochaineBalise = 0;
    long long prochaineSonde = kPeriodeBaliseMs;
    long long prochainAffichage = kPeriodeBaliseMs;
    long long pire = 0;
    long long tours = 0;
    const long long fin = Maintenant() + options_.dureeMs;

    while (!gQuitter && Maintenant() < fin) {
        const long long debut = Maintenant();

        if (options_.diffuse && debut >= prochaineBalise) {
            reseau::Envoie(emission_, "255.255.255.255", kPortBalise, Balise());
            prochaineBalise = debut + kPeriodeBaliseMs;
        }
        if (debut >= prochaineSonde) {
            for (const std::string &m : manuels_) {
                reseau::Envoie(emission_, m, kPortBalise, "SONDE " + std::to_string(identite_));
            }
            prochaineSonde = debut + kPeriodeBaliseMs;
        }

        // Lire sans jamais attendre : au plus kMaxParTour paquets sur chaque socket.
        std::string texte;
        std::string adresse;
        int port = 0;
        for (int i = 0; i < kMaxParTour && reseau::Recoit(ecoute_, texte, adresse, port); ++i) {
            Traite(texte, adresse, port, Maintenant());
        }
        for (int i = 0; i < kMaxParTour && reseau::Recoit(emission_, texte, adresse, port); ++i) {
            Traite(texte, adresse, port, Maintenant());
        }

        std::string ligne;
        while (PrendUneLigne(ligne)) {
            SaisieManuelle(ligne, Maintenant());
        }
        for (const std::string &m : manuels_) {
            if (!repondu_[m] && Maintenant() - premiereSonde_[m] > 3000 &&
                premiereSonde_[m] >= 0) {
                std::printf("%s %s ne repond pas : verifiez l'adresse, le pare-feu, l'hote\n",
                            Temps(Maintenant()).c_str(), m.c_str());
                premiereSonde_[m] = -1;   // un seul message
            }
        }

        const long long now = Maintenant();
        for (const Hote &h : annuaire_.Purge(now)) {
            std::printf("%s hote disparu : %s (derniere balise il y a %lld ms)\n",
                        Temps(now).c_str(), h.nom.c_str(), now - h.dernier);
        }
        if (now >= prochainAffichage) {
            AfficheLaListe(now);
            prochainAffichage = now + kPeriodeBaliseMs;
        }
        std::fflush(stdout);

        const long long duree = Maintenant() - debut;
        if (duree > pire) {
            pire = duree;
        }
        ++tours;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));   // la place du reste de l'image
    }

    const long long fini = Maintenant();
    EcritLaListe(fini);
    std::printf("%s fin : %lld tours de boucle, le plus long a pris %lld ms (budget %lld ms)\n",
                Temps(fini).c_str(), tours, pire, kBudgetImageMs);
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    Options options;
    if (!Lit(argc, argv, options)) {
        std::fprintf(stderr, "usage : decouverte [--nom N] [--port-jeu P] [--adresse A] [--duree S]"
                             " [--liste F] [--manuel IP] [--sans-diffusion] [--sans-clavier]\n");
        return 2;
    }
    if (!reseau::Demarre()) {
        std::fprintf(stderr, "reseau indisponible\n");
        return 1;
    }
    Decouverte d(options);
    int code = 1;
    if (d.Ouvre()) {
        if (options.clavier) {
            std::thread(LitLeClavier).detach();
        }
        code = d.Tourne();
    }
    d.Ferme();
    reseau::Arrete();
    return code;
}
