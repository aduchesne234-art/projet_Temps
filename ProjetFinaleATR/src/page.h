#ifndef PAGE_H
#define PAGE_H

#include <Arduino.h>

// Page web servie par l'ESP32 (copie de html.html)
const char PAGE_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="fr">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Carrefour</title>
  <style>
    body  { font-family: Arial, sans-serif; text-align: center; margin: 10px; }
    svg   { width: 100%; max-width: 600px; background: #fff; border: 2px solid #999; }
    text  { font-size: 12px; text-anchor: middle; fill: #333; }
    .rue  { fill: none; stroke: #999; stroke-width: 2; }

    /* DEL eteintes (pales) puis allumees */
    .rouge { fill: #f0c4c4; }  .rouge.on { fill: #ff1a1a; }
    .jaune { fill: #f3e9b8; }  .jaune.on { fill: #ffcc00; }
    .vert  { fill: #c3e6c3; }  .vert.on  { fill: #00d62f; }

    .btn   { fill: #c62828; stroke: #aaa; stroke-width: 5; cursor: pointer; }
    .btn:active { fill: #5d0f0f; }

    #Reset { font-size: 22px; padding: 18px 36px; margin: 10px; border: none;
             border-radius: 10px; color: white; background: #c62828; cursor: pointer; }
    table  { margin: 0 auto; border-collapse: collapse; }
    th, td { border: 1px solid #999; padding: 6px 14px; }
  </style>
</head>
<body>
  <h2>Contr&ocirc;le du carrefour</h2>
  <p id="etat">Connexion...</p>

  <svg viewBox="0 0 600 600">
    <!-- Trottoirs et lignes -->
    <path class="rue" d="M150 0 V125 Q150 150 125 150 H0 M450 0 V125 Q450 150 475 150 H600
                         M0 450 H125 Q150 450 150 475 V600 M600 450 H475 Q450 450 450 475 V600
                         M300 0 V150 M300 450 V600 M0 300 H150 M450 300 H600"/>
    <text x="300" y="306" style="font-size:22px">N &#8593;</text>

    <!-- Coin Nord-Ouest -->
    <circle class="btn" data-n="5" cx="128" cy="35" r="14"/>
    <text x="98" y="39">PB5</text>
    <circle class="led vert" data-led="5" cx="128" cy="70" r="9"/>
    <circle class="led rouge" data-led="5" data-inv cx="128" cy="102" r="9"/>
    <circle class="btn" data-n="4" cx="35" cy="128" r="14"/>
    <text x="35" y="106">PB4</text>
    <circle class="led vert" data-led="4" cx="70" cy="128" r="9"/>
    <circle class="led rouge" data-led="4" data-inv cx="102" cy="128" r="9"/>

    <!-- Coin Nord-Est -->
    <circle class="btn" data-n="5" cx="472" cy="35" r="14"/>
    <text x="502" y="39">PB5</text>
    <circle class="led vert" data-led="5" cx="472" cy="70" r="9"/>
    <circle class="led rouge" data-led="5" data-inv cx="472" cy="102" r="9"/>
    <circle class="btn" data-n="6" cx="565" cy="128" r="14"/>
    <text x="565" y="106">PB6</text>
    <circle class="led vert" data-led="6" cx="530" cy="128" r="9"/>
    <circle class="led rouge" data-led="6" data-inv cx="498" cy="128" r="9"/>

    <!-- Coin Sud-Est -->
    <circle class="btn" data-n="7" cx="472" cy="565" r="14"/>
    <text x="502" y="569">PB7</text>
    <circle class="led vert" data-led="7" cx="472" cy="530" r="9"/>
    <circle class="led rouge" data-led="7" data-inv cx="472" cy="498" r="9"/>
    <circle class="btn" data-n="6" cx="565" cy="472" r="14"/>
    <text x="565" y="502">PB6</text>
    <circle class="led vert" data-led="6" cx="530" cy="472" r="9"/>
    <circle class="led rouge" data-led="6" data-inv cx="498" cy="472" r="9"/>

    <!-- Coin Sud-Ouest -->
    <circle class="btn" data-n="7" cx="128" cy="565" r="14"/>
    <text x="98" y="569">PB7</text>
    <circle class="led vert" data-led="7" cx="128" cy="530" r="9"/>
    <circle class="led rouge" data-led="7" data-inv cx="128" cy="498" r="9"/>
    <circle class="btn" data-n="4" cx="35" cy="472" r="14"/>
    <text x="35" y="502">PB4</text>
    <circle class="led vert" data-led="4" cx="70" cy="472" r="9"/>
    <circle class="led rouge" data-led="4" data-inv cx="102" cy="472" r="9"/>

    <!-- Boutons vehicules : Ouest, Nord, Est, Sud -->
    <circle class="btn" data-n="0" cx="105" cy="355" r="14"/>
    <text x="105" y="385">PB0</text>
    <circle class="btn" data-n="1" cx="245" cy="105" r="14"/>
    <text x="245" y="80">PB1</text>
    <circle class="btn" data-n="2" cx="495" cy="245" r="14"/>
    <text x="495" y="275">PB2</text>
    <circle class="btn" data-n="3" cx="355" cy="495" r="14"/>
    <text x="355" y="525">PB3</text>
    <text x="145" y="361">&#8594;</text>
    <text x="245" y="141">&#8595;</text>
    <text x="455" y="251">&#8592;</text>
    <text x="355" y="466">&#8593;</text>

    <!-- Feu Ouest : fleche, vert, jaune, rouge -->
    <circle class="led vert" data-led="0" cx="220" cy="320" r="9"/>
    <text x="189" y="324">RD0 &#8592;</text>
    <circle class="led vert" data-led="1" cx="220" cy="350" r="9"/>
    <text x="189" y="354">RD1</text>
    <circle class="led jaune" data-led="2" cx="220" cy="380" r="9"/>
    <text x="189" y="384">RD2</text>
    <circle class="led rouge" data-led="3" cx="220" cy="410" r="9"/>
    <text x="189" y="414">RD3</text>

    <!-- Feu Est : rouge, jaune, vert, fleche -->
    <circle class="led rouge" data-led="8" cx="380" cy="190" r="9"/>
    <text x="413" y="194">RC0</text>
    <circle class="led jaune" data-led="9" cx="380" cy="220" r="9"/>
    <text x="413" y="224">RC1</text>
    <circle class="led vert" data-led="10" cx="380" cy="250" r="9"/>
    <text x="413" y="254">RC2</text>
    <circle class="led vert" data-led="11" cx="380" cy="280" r="9"/>
    <text x="413" y="284">RC3 &#8592;</text>

    <!-- Feu Nord -->
    <circle class="led rouge" data-led="12" cx="205" cy="205" r="9"/>
    <circle class="led jaune" data-led="13" cx="235" cy="205" r="9"/>
    <circle class="led vert" data-led="14" cx="265" cy="205" r="9"/>
    <text x="205" y="230">RC4</text>
    <text x="235" y="230">RC5</text>
    <text x="265" y="230">RC6</text>

    <!-- Feu Sud -->
    <circle class="led vert" data-led="14" cx="335" cy="395" r="9"/>
    <circle class="led jaune" data-led="13" cx="365" cy="395" r="9"/>
    <circle class="led rouge" data-led="12" cx="395" cy="395" r="9"/>
    <text x="335" y="378">RC6</text>
    <text x="365" y="378">RC5</text>
    <text x="395" y="378">RC4</text>
  </svg>

  <!-- Compteur de voitures -->
  <h3>Voitures pass&eacute;es</h3>
  <table>
    <tr><th>Ouest</th><th>Nord</th><th>Est</th><th>Sud</th><th>Total</th></tr>
    <tr><td id="v0">0</td><td id="v1">0</td><td id="v2">0</td><td id="v3">0</td><td id="total">0</td></tr>
  </table>

  <br>
  <button id="Reset">RESET</button>

  <script>
    const bouton = document.getElementById('Reset');
    const etat = document.getElementById('etat');

    // Reponse de l'ESP32 : 15 chiffres pour les DEL;ouest;nord;est;sud
    // Ordre des DEL : RD0 a RD7 (0 a 7), puis RC0 a RC6 (8 a 14)
    function afficher(reponse) {
      const [dels, ...voitures] = reponse.split(';');
      let total = 0;
      voitures.forEach((n, i) => {
        document.getElementById('v' + i).textContent = n;
        total += Number(n);
      });
      document.getElementById('total').textContent = total;

      document.querySelectorAll('.led').forEach(del => {
        let allumee = dels[Number(del.dataset.led)] === '1';
        if ('inv' in del.dataset) allumee = !allumee;   // rouge pieton = inverse du vert
        del.classList.toggle('on', allumee);
      });
      etat.textContent = 'Connecte';
    }

    function envoyer(url, options) {
      return fetch(url, options)
        .then(r => { if (!r.ok) throw new Error(); return r.text(); })
        .then(afficher)
        .catch(() => { etat.textContent = 'ESP32 injoignable'; });
    }

    // Redemarre l'ESP32
    bouton.addEventListener('click', () => {
      fetch('/reset', { method: 'POST' })
        .then(() => { etat.textContent = 'Redemarrage...'; })
        .catch(() => { etat.textContent = 'ESP32 injoignable'; });
    });

    // Boutons PB0 a PB7 : meme effet que les boutons de la maquette
    document.querySelectorAll('.btn').forEach(b => {
      b.addEventListener('click', () => envoyer('/bouton?n=' + b.dataset.n, { method: 'POST' }));
    });

    // Relit l'etat deux fois par seconde
    function actualiser() {
      envoyer('/etat').finally(() => setTimeout(actualiser, 500));
    }
    actualiser();
  </script>
</body>
</html>
)rawliteral";

#endif