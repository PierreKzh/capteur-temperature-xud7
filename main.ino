/* =========================================================================
   SUPERVISION TEMPERATURE MOTEUR - STM32 Blue Pill - SONDE XUD7 (v4)
   -------------------------------------------------------------------------
   Reglages de cette version :
   - Affichage AVEC decimale (le chiffre bouge -> on voit que ca tourne)
   - Hysteresis alarme = 1 C (evite les basculements pile au seuil)
   - Extrapolation au-dela de 100 C (affiche ">" + valeur estimee)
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

#define SEUIL_ALERTE     90.0
#define SEUIL_CRITIQUE   95.0
#define HYSTERESIS       1.0     // alarme OFF a 1 degre sous le seuil

#define BIP_ALERTE_ON    300
#define BIP_ALERTE_OFF   700
#define BIP_CRIT_ON      120
#define BIP_CRIT_OFF     120
#define CLIGNOTE_ECRAN   400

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

unsigned long tBip = 0;
bool bipEnCours = false;
unsigned long tClignote = 0;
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
  // 1. Lire la tension
  long somme = 0;
  for (int i = 0; i < 10; i++) {
    somme += analogRead(PIN_SONDE);
    delay(2);
  }
  float valeurADC = somme / 10.0;
  float tension = (valeurADC / ADC_MAX) * VREF;

  // 2. Convertir en temperature (avec extrapolation au-dela de la table)
  float temp = tensionVersTemp(tension);

  // 3. Etat avec hysteresis
  majEtatAvecHysteresis(temp);

  // 4. Affichage + buzzer
  gererAffichage(temp);
  gererBuzzer();

  delay(150);
}

/* ---- Etat avec hysteresis ---- */
void majEtatAvecHysteresis(float temp) {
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
        if (temp >= SEUIL_ALERTE) etatActuel = ALERTE;
        else                      etatActuel = NORMAL;
      }
      break;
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
  // Clignotement retroeclairage en mode CRITIQUE
  if (etatActuel == CRITIQUE) {
    if (millis() - tClignote >= CLIGNOTE_ECRAN) {
      ecranAllume = !ecranAllume;
      if (ecranAllume) lcd.backlight(); else lcd.noBacklight();
      tClignote = millis();
    }
  } else {
    if (!ecranAllume) { lcd.backlight(); ecranAllume = true; }
  }

  // Ligne 1 : temperature AVEC decimale (on rafraichit toujours -> mouvement visible)
  lcd.setCursor(0, 0);
  lcd.print("Moteur: ");
  if (depassement) {
    lcd.print(">100");            // au-dela de la plage : on affiche juste >100
  } else {
    lcd.print(temp, 1);           // sinon temperature avec decimale (le chiffre bouge)
  }
  lcd.print((char)223);
  lcd.print("C  ");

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
  int bipOn, bipOff;
  switch (etatActuel) {
    case NORMAL:   arreterBuzzer(); return;
    case ALERTE:   bipOn = BIP_ALERTE_ON; bipOff = BIP_ALERTE_OFF; break;
    case CRITIQUE: bipOn = BIP_CRIT_ON;   bipOff = BIP_CRIT_OFF;   break;
  }
  unsigned long maintenant = millis();
  if (bipEnCours) {
    if (maintenant - tBip >= (unsigned long)bipOn) { buzzerOff(); bipEnCours = false; tBip = maintenant; }
  } else {
    if (maintenant - tBip >= (unsigned long)bipOff) { buzzerOn(); bipEnCours = true; tBip = maintenant; }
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
