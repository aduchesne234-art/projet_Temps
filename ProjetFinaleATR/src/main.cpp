// ============================================================
// Carrefour a feux de circulation - ESP32-S3 + FreeRTOS
// Adaptateur: bascules 74LS279 (boutons) + ULN2003 (LEDs)
// + Interface web (Page.h) : etat des DEL, compteur, boutons PB0-PB7, reset
// ============================================================
// 1. Bibliotheques
// ============================================================
#include <Arduino.h>
#include <esp_task_wdt.h>
#include <WiFi.h>
#include <WebServer.h>
#include "Led.h"
#include "BoutonPullup.h"
#include "Page.h"

// ============================================================
// 2. Objets et constantes
// ============================================================

// --- Feux de pietons (traversantes) : HIGH = vert, LOW = rouge ---
Led RD4(13);  // Traverse Ouest
Led RD5(14);  // Traverse Nord
Led RD6(15);  // Traverse Est
Led RD7(16);  // Traverse Sud

// --- Axe Ouest ---
Led RD0(17);  // Fleche gauche
Led RD1(18);  // Vert
Led RD2(21);  // Jaune
Led RD3(47);  // Rouge

// --- Axe Est ---
Led RC0(39);  // Rouge
Led RC1(40);  // Jaune
Led RC2(41);  // Vert
Led RC3(42);  // Fleche gauche

// --- Axes Nord et Sud ---
Led RC4(2);   // Rouge
Led RC5(1);   // Jaune
Led RC6(38);  // Vert

// Ordre identique a la page web : RD0 a RD7 (0 a 7), puis RC0 a RC6 (8 a 14)
Led* TOUTES_LES_LEDS[] = { &RD0,&RD1,&RD2,&RD3,&RD4,&RD5,&RD6,&RD7,
                           &RC0,&RC1,&RC2,&RC3,&RC4,&RC5,&RC6 };
const int NB_LEDS = sizeof(TOUTES_LES_LEDS) / sizeof(TOUTES_LES_LEDS[0]);

// --- Boutons de l'ESP32 (pull-up interne, actifs a LOW) ---
#define PIN_URGENCE 0     // vehicule d'urgence
#define PIN_CONFLIT 45    // simule "4 feux verts en meme temps"
#define PIN_REINIT  48    // sortie du mode urgence

BoutonPullup BP_URGENCE(PIN_URGENCE);
BoutonPullup BP_CONFLIT(PIN_CONFLIT);
BoutonPullup BP_REINIT(PIN_REINIT);

// --- Remise a zero des bascules (SORTIE, active a LOW) ---
#define PIN_RESET_BASCULE 12

// --- Bits de demandes dans l'event group ---
#define BIT_PIETON_NORD   (1 << 0)
#define BIT_PIETON_SUD    (1 << 1)
#define BIT_PIETON_EST    (1 << 2)
#define BIT_PIETON_OUEST  (1 << 3)
#define BIT_VEH_OUEST_G   (1 << 4)
#define BIT_VEH_NORD      (1 << 5)
#define BIT_VEH_EST_G     (1 << 6)
#define BIT_VEH_SUD       (1 << 7)

#define BITS_PIETON   (BIT_PIETON_NORD | BIT_PIETON_SUD | BIT_PIETON_EST | BIT_PIETON_OUEST)
#define BITS_FLECHES  (BIT_VEH_OUEST_G | BIT_VEH_EST_G)
#define BITS_NS       (BIT_VEH_NORD | BIT_VEH_SUD)

// --- Sorties Q des 8 bascules 74LS279 (actives a HIGH) ---
// Les deux tableaux sont dans le meme ordre: Ouest-G, Nord, Est-G, Sud, puis pietons Ouest, Nord, Est, Sud
// C'est aussi l'ordre des boutons PB0 a PB7 de la page web.
const uint8_t PINS_BASCULES[8] = { 5, 4, 6, 7, 8, 9, 10, 11 };
const EventBits_t BITS_BASCULES[8] = { BIT_VEH_OUEST_G, BIT_VEH_NORD, BIT_VEH_EST_G, BIT_VEH_SUD,
                                       BIT_PIETON_OUEST, BIT_PIETON_NORD, BIT_PIETON_EST, BIT_PIETON_SUD };

// --- Traverses pietons (meme ordre: Ouest, Nord, Est, Sud) ---
const char* NOMS_TRAVERSES[4] = { "Ouest", "Nord", "Est", "Sud" };
const EventBits_t BIT_TRAVERSE[4] = { BIT_PIETON_OUEST, BIT_PIETON_NORD, BIT_PIETON_EST, BIT_PIETON_SUD };
Led* LED_TRAVERSE[4] = { &RD4, &RD5, &RD6, &RD7 };

// --- Durees (ms) ---
#define DEGAGEMENT_MS         1000    // tout rouge entre deux sequences
#define DUREE_URGENCE         8000    // passage du vehicule d'urgence
#define DUREE_PIETON_MS       20000   // duree totale de la traversee
#define DUREE_CLIGNOTEMENT_MS 2000    // avertissement de fin de traversee
#define NB_CLIGNOTEMENTS      3

// --- WiFi et serveur web ---
// Si la connexion echoue (10 s), l'ESP32 cree son propre reseau "Carrefour" (ouvrir 192.168.4.1).
const char* WIFI_SSID = "TGE-IOT";
const char* WIFI_MDP  = "iOTN3t$$";
const char* AP_SSID   = "Carrefour";
const char* AP_MDP    = "carrefour123";   // 8 caracteres minimum

WebServer serveur(80);

// --- Compteur de voitures (Ouest, Nord, Est, Sud) : lu par la page web ---
uint32_t compteurVoitures[4] = { 0, 0, 0, 0 };
portMUX_TYPE muxCompteurs = portMUX_INITIALIZER_UNLOCKED;

// --- Objets FreeRTOS ---
EventGroupHandle_t Demandes;       // memoire des demandes (8 bits)
QueueHandle_t      queuePietons;   // quelle traverse a ete demandee, et quand
SemaphoreHandle_t  semDetection;   // ISR des bascules -> taskDetection
SemaphoreHandle_t  semBoutons;     // ISR des 3 boutons -> taskBoutons
SemaphoreHandle_t  mutexSerial;    // protege le port serie
SemaphoreHandle_t  mutexDemandes;  // bascules ET page web enregistrent des demandes

struct DemandePieton {
  uint8_t  traverse;      // 0 = Ouest, 1 = Nord, 2 = Est, 3 = Sud
  uint32_t instant_ms;    // millis() au moment de l'appui
};

// Drapeaux partages entre ISR et taches
volatile bool urgenceDemandee = false;
volatile bool conflitDetecte  = false;
volatile bool reinitDemande   = false;
volatile bool logUrgence = false;
volatile bool logConflit = false;
volatile bool logReinit  = false;

void verifierEvenements();   // declaration anticipee (utilisee par attendre)

// ============================================================
// 3. Fonctions utilitaires
// ============================================================

// Attente decoupee en tranches de 100 ms: nourrit le chien de garde
// et detecte une urgence ou un conflit. Seulement dans le controleur.
void attendre(uint32_t ms) {
  while (ms > 0) {
    uint32_t t = (ms > 100) ? 100 : ms;
    vTaskDelay(pdMS_TO_TICKS(t));
    esp_task_wdt_reset();
    verifierEvenements();
    ms -= t;
  }
}

// Ecriture serie protegee par mutex
void logMsg(const char *msg) {
  if (xSemaphoreTake(mutexSerial, pdMS_TO_TICKS(100)) == pdTRUE) {
    Serial.println(msg);
    xSemaphoreGive(mutexSerial);
  }
}

// Impulsion LOW sur le reset des bascules
void viderBascules() {
  digitalWrite(PIN_RESET_BASCULE, LOW);
  delayMicroseconds(50);
  digitalWrite(PIN_RESET_BASCULE, HIGH);
}

// Lit les 8 bascules et retourne les bits des appuis memorises
EventBits_t lireBascules() {
  EventBits_t bits = 0;
  for (int i = 0; i < 8; i++)
    if (digitalRead(PINS_BASCULES[i]) == HIGH) bits |= BITS_BASCULES[i];
  return bits;
}

// Envoie dans la queue chaque traverse nouvellement demandee
void signalerPietons(EventBits_t nouveaux) {
  for (uint8_t i = 0; i < 4; i++) {
    if (nouveaux & BIT_TRAVERSE[i]) {
      DemandePieton d = { i, millis() };
      if (xQueueSend(queuePietons, &d, 0) != pdTRUE)    // 0 = ne bloque pas si pleine
        logMsg("Queue pietons pleine: evenement perdu");
    }
  }
}

// Enregistre des demandes: utilisee par taskDetection (bascules) ET par la page web.
// Leve les bits, remplit la queue pietons, compte une voiture par nouvelle demande vehicule.
void enregistrerDemandes(EventBits_t bits) {
  if (xSemaphoreTake(mutexDemandes, pdMS_TO_TICKS(100)) != pdTRUE) return;

  EventBits_t avant = xEventGroupGetBits(Demandes);
  xEventGroupSetBits(Demandes, bits);

  EventBits_t nouveaux = bits & ~avant;   // seulement les demandes pas deja en attente
  signalerPietons(nouveaux & BITS_PIETON);
  if (nouveaux & BITS_PIETON)  logMsg("Demande pieton enregistree");
  if (nouveaux & ~BITS_PIETON) logMsg("Demande vehicule enregistree");

  // BITS_BASCULES[0..3] = vehicules Ouest, Nord, Est, Sud (meme ordre que le compteur)
  portENTER_CRITICAL(&muxCompteurs);
  for (int i = 0; i < 4; i++)
    if (nouveaux & BITS_BASCULES[i]) compteurVoitures[i]++;
  portEXIT_CRITICAL(&muxCompteurs);

  xSemaphoreGive(mutexDemandes);
}

// ============================================================
// 4. Gestion des feux (appelees seulement par le controleur)
// ============================================================

// Allume ou eteint seulement les traverses de la liste
void traversees(EventBits_t servis, bool on) {
  for (uint8_t i = 0; i < 4; i++)
    if (servis & BIT_TRAVERSE[i]) { if (on) LED_TRAVERSE[i]->allumer(); else LED_TRAVERSE[i]->eteindre(); }
}

void traversante(bool on) { traversees(BITS_PIETON, on); }

// Etat de securite: tous les feux rouges, pietons au rouge
void toutRouge() {
  RD0.eteindre(); RD1.eteindre(); RD2.eteindre(); RD3.allumer();   // Ouest
  RC0.allumer();  RC1.eteindre(); RC2.eteindre(); RC3.eteindre();  // Est
  RC4.allumer();  RC5.eteindre(); RC6.eteindre();                  // Nord et Sud
  traversante(false);
}

void vertOuestEst() {
  toutRouge();
  RD3.eteindre(); RD1.allumer();
  RC0.eteindre(); RC2.allumer();
}

void vertNordSud() {
  toutRouge();
  RC4.eteindre(); RC6.allumer();
}

void jauneOuestEst() {
  toutRouge();
  RD3.eteindre(); RD2.allumer();
  RC0.eteindre(); RC1.allumer();
  attendre(3000);
  toutRouge();
  attendre(DEGAGEMENT_MS);
}

void jauneNordSud() {
  toutRouge();
  RC4.eteindre(); RC5.allumer();
  attendre(3000);
  toutRouge();
  attendre(DEGAGEMENT_MS);
}

// ============================================================
// 5. Phases du cycle
// ============================================================
void phaseFleches() {
  EventBits_t d = xEventGroupGetBits(Demandes);
  xEventGroupClearBits(Demandes, BITS_FLECHES);   // efface au debut
  if (d & BIT_VEH_OUEST_G) RD0.allumer();
  if (d & BIT_VEH_EST_G)   RC3.allumer();
  attendre(5000);
  toutRouge();
  attendre(DEGAGEMENT_MS);
}

void phaseNordSud() {
  bool vehicules = xEventGroupGetBits(Demandes) & BITS_NS;
  xEventGroupClearBits(Demandes, BITS_NS);        // efface au debut
  logMsg(vehicules ? "Phase Nord-Sud (vehicule: 8 s)" : "Phase Nord-Sud (aucun vehicule: 4 s)");
  vertNordSud();
  attendre(vehicules ? 8000 : 4000);
  jauneNordSud();
}

void clignoterTraversantes(EventBits_t servis) {
  const uint32_t demi = DUREE_CLIGNOTEMENT_MS / (2 * NB_CLIGNOTEMENTS);
  for (int i = 0; i < NB_CLIGNOTEMENTS; i++) {
    traversees(servis, false);  attendre(demi);
    traversees(servis, true);   attendre(demi);
  }
}

void phasePieton() {
  toutRouge();                                    // voitures au rouge

  // La queue dit quelles traverses ont ete demandees
  EventBits_t servis = 0;
  DemandePieton d;
  while (xQueueReceive(queuePietons, &d, 0) == pdTRUE) {
    servis |= BIT_TRAVERSE[d.traverse];
    char buf[70];
    snprintf(buf, sizeof(buf), "Traverse %s servie (demandee il y a %lu ms)",
             NOMS_TRAVERSES[d.traverse], (unsigned long)(millis() - d.instant_ms));
    logMsg(buf);
  }
  if (servis == 0) servis = xEventGroupGetBits(Demandes) & BITS_PIETON;   // securite si un message a ete perdu

  traversees(servis, true);                                   // vert fixe
  attendre(DUREE_PIETON_MS - DUREE_CLIGNOTEMENT_MS);
  logMsg("Pieton: fin de traversee imminente");
  clignoterTraversantes(servis);                              // avertissement

  traversante(false);                                         // rouge
  xEventGroupClearBits(Demandes, servis);                     // efface a la fin, seulement les servies
  attendre(DEGAGEMENT_MS);
}

// Sert les demandes en attente (fleches, puis pietons)
void servirDemandes() {
  if (xEventGroupGetBits(Demandes) & BITS_FLECHES) phaseFleches();
  if (xEventGroupGetBits(Demandes) & BITS_PIETON)  phasePieton();
}

// ============================================================
// 6. Interruptions (ISR): elles levent seulement un drapeau
// ============================================================
void IRAM_ATTR isrDetection() {
  BaseType_t reveil = pdFALSE;
  xSemaphoreGiveFromISR(semDetection, &reveil);
  portYIELD_FROM_ISR(reveil);
}

void IRAM_ATTR isrUrgence() {
  static uint32_t dernier = 0;
  uint32_t t = millis();
  if (t - dernier > 200) {                 // anti-rebond
    dernier = t;
    urgenceDemandee = true;
    logUrgence = true;
    BaseType_t reveil = pdFALSE;
    xSemaphoreGiveFromISR(semBoutons, &reveil);
    portYIELD_FROM_ISR(reveil);
  }
}

void IRAM_ATTR isrConflit() {
  static uint32_t dernier = 0;
  uint32_t t = millis();
  if (t - dernier > 200) {
    dernier = t;
    conflitDetecte = true;
    logConflit = true;
    BaseType_t reveil = pdFALSE;
    xSemaphoreGiveFromISR(semBoutons, &reveil);
    portYIELD_FROM_ISR(reveil);
  }
}

void IRAM_ATTR isrReinit() {
  static uint32_t dernier = 0;
  uint32_t t = millis();
  if (t - dernier > 200) {
    dernier = t;
    reinitDemande = true;
    logReinit = true;
    BaseType_t reveil = pdFALSE;
    xSemaphoreGiveFromISR(semBoutons, &reveil);
    portYIELD_FROM_ISR(reveil);
  }
}

// ============================================================
// 7. Modes speciaux
// ============================================================

// Mode conflit: rouges clignotants jusqu'a l'appui sur REINIT, puis redemarrage
void modeRougeClignotant() {
  logMsg("MODE URGENCE: rouge clignotant");
  reinitDemande = false;              // ignore un vieil appui sur REINIT
  bool on = true;

  while (!reinitDemande) {
    RD0.eteindre(); RD1.eteindre(); RD2.eteindre();
    RC1.eteindre(); RC2.eteindre(); RC3.eteindre();
    RC5.eteindre(); RC6.eteindre();
    traversante(false);
    if (on) { RD3.allumer();  RC0.allumer();  RC4.allumer();  }
    else    { RD3.eteindre(); RC0.eteindre(); RC4.eteindre(); }
    on = !on;
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_task_wdt_reset();
  }

  logMsg("Reinitialisation du programme");
  vTaskDelay(pdMS_TO_TICKS(200));
  esp_restart();                      // repart de zero: tout rouge, puis cycle normal
}

// Vehicule d'urgence: sauvegarde l'etat des LEDs, tout rouge, puis restaure
void passageUrgence() {
  logMsg("Vehicule d'urgence: tout rouge");
  bool sauvegarde[NB_LEDS];
  for (int i = 0; i < NB_LEDS; i++) sauvegarde[i] = TOUTES_LES_LEDS[i]->getEtat();

  toutRouge();

  uint32_t reste = DUREE_URGENCE;
  while (reste > 0) {
    if (conflitDetecte) modeRougeClignotant();   // le conflit est prioritaire
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_task_wdt_reset();
    reste -= 100;
  }

  for (int i = 0; i < NB_LEDS; i++) {
    if (sauvegarde[i]) TOUTES_LES_LEDS[i]->allumer();
    else               TOUTES_LES_LEDS[i]->eteindre();
  }
  urgenceDemandee = false;            // ignore les appuis faits pendant le passage
  logMsg("Reprise de la sequence");
}

void verifierEvenements() {
  if (conflitDetecte)  modeRougeClignotant();
  if (urgenceDemandee) passageUrgence();
}

// ============================================================
// 8. Serveur web
// ============================================================

// Etat envoye a la page : "15 chiffres;ouest;nord;est;sud"
// ex: "000100001001100;3;0;1;2"
String construireEtat() {
  char dels[NB_LEDS + 1];
  for (int i = 0; i < NB_LEDS; i++) dels[i] = TOUTES_LES_LEDS[i]->getEtat() ? '1' : '0';
  dels[NB_LEDS] = '\0';

  uint32_t c[4];
  portENTER_CRITICAL(&muxCompteurs);
  for (int i = 0; i < 4; i++) c[i] = compteurVoitures[i];
  portEXIT_CRITICAL(&muxCompteurs);

  char reponse[80];
  snprintf(reponse, sizeof(reponse), "%s;%lu;%lu;%lu;%lu", dels,
           (unsigned long)c[0], (unsigned long)c[1], (unsigned long)c[2], (unsigned long)c[3]);
  return String(reponse);
}

// GET / : envoie la page HTML
void webPage() {
  serveur.send_P(200, "text/html", PAGE_HTML);
}

// GET /etat : etat des DEL + compteur
void webEtat() {
  serveur.send(200, "text/plain", construireEtat());
}

// POST /bouton?n=0..7 : meme effet qu'un appui sur la bascule PBn
void webBouton() {
  if (!serveur.hasArg("n")) { serveur.send(400, "text/plain", "parametre n manquant"); return; }
  int n = serveur.arg("n").toInt();
  if (n < 0 || n > 7)       { serveur.send(400, "text/plain", "n doit etre 0 a 7");     return; }

  logMsg(n < 4 ? "WEB: bouton vehicule" : "WEB: bouton pieton");
  enregistrerDemandes(BITS_BASCULES[n]);
  serveur.send(200, "text/plain", construireEtat());
}

// POST /reset : redemarre l'ESP32
void webReset() {
  serveur.send(200, "text/plain", "redemarrage");
  logMsg("WEB: redemarrage demande");
  vTaskDelay(pdMS_TO_TICKS(300));     // laisse partir la reponse
  esp_restart();
}

// Essaie le reseau WiFi, sinon cree un point d'acces
void demarrerWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_MDP);
  Serial.print("Connexion WiFi");
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Page web: http://");
    Serial.println(WiFi.localIP());
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_MDP);
    Serial.printf("Point d'acces \"%s\" (mdp: %s)\n", AP_SSID, AP_MDP);
    Serial.print("Page web: http://");
    Serial.println(WiFi.softAPIP());
  }
}

// ============================================================
// 9. Taches
// ============================================================

// Controleur: le seul qui touche aux LEDs. Alterne Ouest-Est et Nord-Sud,
// et insere les fleches et les pietons entre les deux.
void taskControleur(void *pv) {
  esp_task_wdt_add(NULL);
  toutRouge();
  attendre(1000);

  while (true) {
    vertOuestEst();
    attendre(8000);
    jauneOuestEst();       // se termine par tout rouge
    servirDemandes();      // entre Ouest-Est et Nord-Sud

    phaseNordSud();        // se termine aussi par tout rouge
    servirDemandes();      // entre Nord-Sud et Ouest-Est
  }
}

// Detection: lit les 8 bascules, leve les bits, puis les vide
void taskDetection(void *pv) {
  esp_task_wdt_add(NULL);
  while (true) {
    if (xSemaphoreTake(semDetection, pdMS_TO_TICKS(1000)) == pdTRUE) {
      vTaskDelay(pdMS_TO_TICKS(50));            // laisse passer les rebonds

      // Tant qu'une bascule est a 1: on enregistre, on vide, on re-verifie.
      // Si le bouton est tenu, on attend le relachement (max 3 s).
      uint32_t t0 = millis();
      EventBits_t bits;
      while ((bits = lireBascules()) && (millis() - t0 < 3000)) {
        enregistrerDemandes(bits);              // meme fonction que la page web
        viderBascules();
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_task_wdt_reset();
      }

      xSemaphoreTake(semDetection, 0);          // jette les reveils causes par les rebonds
    }
    esp_task_wdt_reset();
  }
}

// Boutons: affiche les appuis sur les 3 boutons de controle
void taskBoutons(void *pv) {
  esp_task_wdt_add(NULL);
  while (true) {
    if (xSemaphoreTake(semBoutons, pdMS_TO_TICKS(1000)) == pdTRUE) {
      if (logUrgence) { logUrgence = false; logMsg("BOUTON: Vehicule d'urgence appuye"); }
      if (logConflit) { logConflit = false; logMsg("BOUTON: Conflit (4 feux verts) appuye"); }
      if (logReinit)  { logReinit  = false; logMsg("BOUTON: Reinitialisation appuye"); }
    }
    esp_task_wdt_reset();
  }
}

// Web: repond aux requetes de la page (etat, boutons, reset).
// Pas inscrite au chien de garde: un client lent peut bloquer handleClient() quelques secondes.
void taskWeb(void *pv) {
  while (true) {
    serveur.handleClient();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

// ============================================================
// 10. Setup et loop
// ============================================================
void setup() {
  Serial.begin(115200);

  // Objets FreeRTOS EN PREMIER (logMsg et les ISR en dependent)
  Demandes      = xEventGroupCreate();
  queuePietons  = xQueueCreate(8, sizeof(DemandePieton));
  semDetection  = xSemaphoreCreateBinary();
  semBoutons    = xSemaphoreCreateBinary();
  mutexSerial   = xSemaphoreCreateMutex();
  mutexDemandes = xSemaphoreCreateMutex();

  // Chien de garde: 5 s, redemarrage si depasse
  #if ESP_ARDUINO_VERSION_MAJOR >= 3
    esp_task_wdt_config_t cfg = { .timeout_ms = 5000, .idle_core_mask = 0, .trigger_panic = true };
    esp_task_wdt_reconfigure(&cfg);
  #else
    esp_task_wdt_init(5, true);
  #endif

  if (esp_reset_reason() == ESP_RST_TASK_WDT)
    Serial.println("Redemarrage cause par le chien de garde!");

  // LEDs, puis etat de securite
  for (Led* l : TOUTES_LES_LEDS) l->begin();
  toutRouge();

  // Entrees des bascules et boutons de l'ESP32
  for (uint8_t p : PINS_BASCULES) pinMode(p, INPUT);
  BP_URGENCE.begin(); BP_CONFLIT.begin(); BP_REINIT.begin();

  // Sortie de remise a zero (repos = HIGH), puis etat propre
  pinMode(PIN_RESET_BASCULE, OUTPUT);
  digitalWrite(PIN_RESET_BASCULE, HIGH);
  viderBascules();

  // Interruptions (apres la creation des objets FreeRTOS)
  for (uint8_t p : PINS_BASCULES)
    attachInterrupt(digitalPinToInterrupt(p), isrDetection, RISING);
  attachInterrupt(digitalPinToInterrupt(PIN_URGENCE), isrUrgence, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_CONFLIT), isrConflit, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_REINIT),  isrReinit,  FALLING);

  // WiFi + routes du serveur web
  demarrerWiFi();
  serveur.on("/",       HTTP_GET,  webPage);
  serveur.on("/etat",   HTTP_GET,  webEtat);
  serveur.on("/bouton", HTTP_POST, webBouton);
  serveur.on("/reset",  HTTP_POST, webReset);
  serveur.onNotFound([]() { serveur.send(404, "text/plain", "introuvable"); });
  serveur.begin();

  // Taches: web sur le coeur 0, controleur  detection et boutons sur le coeur 1
  xTaskCreatePinnedToCore(taskDetection,  "Detection",  4096, NULL, 3, NULL, 1);
  xTaskCreatePinnedToCore(taskBoutons,    "Boutons",    4096, NULL, 2, NULL, 1);
  xTaskCreatePinnedToCore(taskWeb,        "Web",        8192, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(taskControleur, "Controleur", 4096, NULL, 1, NULL, 1);
}

void loop() {
  vTaskDelay(portMAX_DELAY);   // FreeRTOS fait tout le travail
}