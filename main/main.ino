/* =========================================================================
   SUPERVISION TEMPERATURE MOTEUR - STM32 Blue Pill - SONDE XUD7 (v5)
   -------------------------------------------------------------------------
   Reglages de cette version :
   - Affichage SANS decimale, valeur tronquee (96.0 a 96.9 -> "96")
   - Alerte   : ON des 96.0 C, OFF sous 95.0 C
                3 bips (espaces de 0.5 s) toutes les 5 s, ecran fixe
   - Critique : ON des 100.0 C, OFF sous 99.0 C
                bip long 1 s toutes les 1 s + ecran qui clignote toutes les 5 s
   - Au-dela de la table (tension <= dernier point) : affiche ">100"
   ========================================================================= */

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

/* ---------------------- REGLAGES ---------------------- */

#define PIN_SONDE     PA2
#define PIN_BUZZER    PA1
#define PIN_SCL       PB8
#define PIN_SDA       PB9

#define BUZZER_PASSIF   false
#define BUZZER_FREQ     2000

#define SEUIL_ALERTE     96.0
#define SEUIL_CRITIQUE   100.0
#define HYSTERESIS       1.0     // alarme OFF quand on repasse SOUS (seuil - 1)

// Alerte : NB_BIPS bips de BIP_ALERTE_ON ms, separes de BIP_ALERTE_PAUSE ms,
// le motif recommence toutes les CYCLE_ALERTE ms
#define NB_BIPS_ALERTE    3
#define BIP_ALERTE_ON     200
#define BIP_ALERTE_PAUSE  500
#define CYCLE_ALERTE      5000

// Critique : bip de BIP_CRIT_ON ms puis silence BIP_CRIT_OFF ms
#define BIP_CRIT_ON       1000
#define BIP_CRIT_OFF      1000

// Critique : l'ecran s'eteint ECRAN_OFF_DUREE ms toutes les CYCLE_ECRAN ms
#define CYCLE_ECRAN       5000
#define ECRAN_OFF_DUREE   500

#define PERIODE_MESURE    200    // ms entre deux mesures / rafraichissements LCD

#define ADRESSE_LCD      0x27
#define VREF             3.3
#define ADC_MAX          4095.0

/* ---- TABLE tension -> temperature ---- */
const int NB_POINTS = 15;
const float tableTension[NB_POINTS] = {
  2.350, 2.190, 2.120, 2.064, 1.958, 1.757, 1.590,
  1.476, 1.312, 1.170, 1.008, 0.908, 0.741, 0.491, 0.486
};
const float tableTemp[NB_POINTS] = {
  25, 33, 39, 41, 45, 51, 55,
  60, 65, 70, 76, 80, 85, 95, 100
};

/* ----------------------------------------------------- */

LiquidCrystal_I2C lcd(ADRESSE_LCD, 16, 2);

enum Etat { NORMAL, ALERTE, CRITIQUE };
Etat etatActuel = NORMAL;

unsigned long tDebutEtat = 0;     // instant d'entree dans l'etat actuel
unsigned long tMesure = 0;
float temperature = 0;
bool bipEnCours = false;
bool ecranAllume = true;
Etat dernierEtatAffiche = (Etat)(-1);
bool depassement = false;

void setup() {
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_SONDE, INPUT_ANALOG);
  analogReadResolution(12);

  Wire.setSCL(PIN_SCL);
  Wire.setSDA(PIN_SDA);
  Wire.begin();

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("  SUPERVISION");
  lcd.setCursor(0, 1);
  lcd.print("   MOTEUR");
  delay(1500);
  lcd.clear();
}

void loop() {
  // Mesure + affichage toutes les PERIODE_MESURE ms (sans bloquer le buzzer)
  if (millis() - tMesure >= PERIODE_MESURE) {
    tMesure = millis();

    // 1. Lire la tension (moyenne de 10 lectures)
    long somme = 0;
    for (int i = 0; i < 10; i++) {
      somme += analogRead(PIN_SONDE);
      delay(2);
    }
    float valeurADC = somme / 10.0;
    float tension = (valeurADC / ADC_MAX) * VREF;

    // 2. Convertir en temperature
    temperature = tensionVersTemp(tension);

    // 3. Etat avec hysteresis
    majEtatAvecHysteresis(temperature);

    // 4. Affichage
    gererAffichage(temperature);
  }

  // Buzzer et clignotement geres a chaque tour pour des durees precises
  gererBuzzer();
  gererRetroeclairage();
}

/* ---- Etat avec hysteresis ---- */
void majEtatAvecHysteresis(float temp) {
  Etat avant = etatActuel;
  switch (etatActuel) {
    case NORMAL:
      if (temp >= SEUIL_CRITIQUE)      etatActuel = CRITIQUE;
      else if (temp >= SEUIL_ALERTE)   etatActuel = ALERTE;
      break;
    case ALERTE:
      if (temp >= SEUIL_CRITIQUE)                 etatActuel = CRITIQUE;
      else if (temp < SEUIL_ALERTE - HYSTERESIS)  etatActuel = NORMAL;
      break;
    case CRITIQUE:
      if (temp < SEUIL_CRITIQUE - HYSTERESIS) {
        if (temp >= SEUIL_ALERTE - HYSTERESIS) etatActuel = ALERTE;
        else                      etatActuel = NORMAL;
      }
      break;
  }
  if (etatActuel != avant) {
    tDebutEtat = millis();   // le motif sonore/visuel repart du debut
  }
}

/* ---- Conversion tension -> temperature avec extrapolation ---- */
float tensionVersTemp(float v) {
  depassement = false;
  if (v >= tableTension[0]) return tableTemp[0];

  if (v <= tableTension[NB_POINTS - 1]) {
    depassement = true;                 // au-dela de la plage mesuree
    return tableTemp[NB_POINTS - 1];    // on garde 100 comme valeur, le ">" signale le depassement
  }

  for (int i = 0; i < NB_POINTS - 1; i++) {
    float vHaut = tableTension[i];
    float vBas  = tableTension[i + 1];
    if (v <= vHaut && v >= vBas) {
      float tHaut = tableTemp[i];
      float tBas  = tableTemp[i + 1];
      return tHaut + (v - vHaut) * (tBas - tHaut) / (vBas - vHaut);
    }
  }
  return -1;
}

/* ---------------- AFFICHAGE ---------------- */
void gererAffichage(float temp) {
  // Ligne 1 : temperature SANS decimale, tronquee (96.7 -> 96)
  // -> l'alerte se declenche exactement quand "96" apparait
  lcd.setCursor(0, 0);
  lcd.print("Moteur: ");
  if (depassement) {
    lcd.print(">100");            // au-dela de la plage mesuree
  } else {
    lcd.print((int)temp);         // troncature : on ne garde que l'unite
  }
  lcd.print((char)223);
  lcd.print("C    ");

  // Ligne 2 : statut (change seulement si l'etat change)
  if (etatActuel != dernierEtatAffiche) {
    dernierEtatAffiche = etatActuel;
    lcd.setCursor(0, 1);
    switch (etatActuel) {
      case NORMAL:   lcd.print(">> OK           "); break;
      case ALERTE:   lcd.print(">> ALERTE TEMP  "); break;
      case CRITIQUE: lcd.print("!! SURCHAUFFE !!"); break;
    }
  }
}

/* ---------------- BUZZER ---------------- */
void gererBuzzer() {
  unsigned long t = millis() - tDebutEtat;
  bool doitSonner = false;

  switch (etatActuel) {
    case NORMAL:
      doitSonner = false;
      break;

    case ALERTE: {
      // 3 bips espaces de 0.5 s, puis silence jusqu'a la fin des 5 s
      unsigned long phase = t % CYCLE_ALERTE;
      for (int i = 0; i < NB_BIPS_ALERTE; i++) {
        unsigned long debut = (unsigned long)i * (BIP_ALERTE_ON + BIP_ALERTE_PAUSE);
        if (phase >= debut && phase < debut + BIP_ALERTE_ON) doitSonner = true;
      }
      break;
    }

    case CRITIQUE:
      // bip long 1 s, silence 1 s
      doitSonner = (t % (BIP_CRIT_ON + BIP_CRIT_OFF)) < BIP_CRIT_ON;
      break;
  }

  if (doitSonner && !bipEnCours)      { buzzerOn();  bipEnCours = true;  }
  else if (!doitSonner && bipEnCours) { buzzerOff(); bipEnCours = false; }
}

/* ------------- RETROECLAIRAGE (CRITIQUE uniquement) ------------- */
void gererRetroeclairage() {
  bool doitEtreAllume = true;
  if (etatActuel == CRITIQUE) {
    // eteint pendant ECRAN_OFF_DUREE a la fin de chaque cycle de 5 s
    unsigned long phase = (millis() - tDebutEtat) % CYCLE_ECRAN;
    doitEtreAllume = phase < (CYCLE_ECRAN - ECRAN_OFF_DUREE);
  }
  if (doitEtreAllume != ecranAllume) {
    ecranAllume = doitEtreAllume;
    if (ecranAllume) lcd.backlight(); else lcd.noBacklight();
  }
}

void arreterBuzzer() { if (bipEnCours) { buzzerOff(); bipEnCours = false; } }
void buzzerOn()  {
#if BUZZER_PASSIF
  tone(PIN_BUZZER, BUZZER_FREQ);
#else
  digitalWrite(PIN_BUZZER, HIGH);
#endif
}
void buzzerOff() {
#if BUZZER_PASSIF
  noTone(PIN_BUZZER);
#else
  digitalWrite(PIN_BUZZER, LOW);
#endif
}
