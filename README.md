# Capteur de température XUD7

> **Attention :** projet perso, fourni sans aucune garantie. L'étalonnage a été mesuré sur une seule sonde : vérifiez-le avec la vôtre, et ne comptez pas uniquement sur ce montage pour protéger le moteur.

## Présentation

Montage qui affiche la température d'un moteur XUD7 sur un écran LCD et déclenche un buzzer en cas de surchauffe.

![Schéma de câblage](schema.drawio.png)

## Matériel

- STM32 Blue Pill
- Sonde de température XUD7
- Écran LCD 16x2 I2C (adresse `0x27`)
- Buzzer et transistor NPN 2N2222
- Résistances 1 kΩ, condensateur 100 nF
- Convertisseur 12 V vers 3,3 V

## Branchements

| Broche STM32 | Rôle |
|---|---|
| PA2 | Sonde (pont diviseur) |
| PA1 | Buzzer (via le transistor) |
| PB8 | SCL de l'écran |
| PB9 | SDA de l'écran |

## Alarmes

| État | Activation | Arrêt | Buzzer | Écran |
|---|---|---|---|---|
| Alerte | 96 °C | sous 95 °C | 3 bips toutes les 5 s | fixe |
| Critique | 100 °C | sous 99 °C | 1 s de bip, 1 s de silence | clignote toutes les 5 s |

Les seuils et les motifs se règlent en haut de `main/main.ino`.

## Installation

1. Installer le support des cartes STM32 (STM32duino) dans l'IDE Arduino.
2. Installer la bibliothèque `LiquidCrystal_I2C`.
3. Ouvrir `main/main.ino`, choisir la carte Blue Pill et téléverser.

## Étalonnage

La table tension → température du code vient des relevés du dossier `Documentation/`. Elle correspond à une seule sonde : il faut la vérifier avec la vôtre.

**Limite connue :** entre 95 °C et 100 °C, la tension relevée ne varie que de 5 mV (0,491 V à 0,486 V). La mesure est donc peu précise dans cette zone, qui est aussi celle des alarmes.

## Licence

[MIT](LICENSE)
