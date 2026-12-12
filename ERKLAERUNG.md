# Jarhead – einfach erklärt

> Unbekannter Begriff? Alle Fachwörter, Einstellungen und Messgrößen stehen im
> **[Glossar](GLOSSAR.md)** – mit Erklärung, Standardwert, Stelle im Code und dem Experiment,
> das ihre Wirkung gezeigt hat.

## Worum geht es?

Jarhead ist ein kleines künstliches „Gehirn“ in C. Es lernt ohne Lehrer (niemand sagt ihm,
was richtig ist) und baut seine eigenen Verbindungen um.

Die Forschungsfrage:

> Wenn das Netz etwas gelernt und dann wieder vergessen hat – lernt es dieses Etwas beim
> zweiten Mal schneller?

Beim Menschen kennt man das: Eine Sprache, die man als Kind konnte und vergessen hat, lernt
man später schneller wieder. Fachleute nennen das **„Savings“** (Ersparnis).

---

## Das Netz in Bildern

**Neuronen sind wie kleine Akkus.** Jedes Neuron sammelt Strom von anderen Neuronen. Wird der
Akku voll genug (die *Schwelle* ist erreicht), „feuert“ es: Es schickt einen kurzen Impuls
weiter und ist danach wieder leer. Ohne Nachschub entlädt sich der Akku langsam von selbst.

Es gibt zwei Sorten:
- **64 Eingangs-Neuronen** – das sind die „Augen“. Sie bekommen die Muster von außen.
- **256 innere Neuronen** – hier passiert das Lernen.

**Verbindungen (Synapsen)** sind wie Wasserleitungen zwischen Neuronen. Jede hat eine
**Stärke** (das *Gewicht*): Eine dicke Leitung gibt viel Strom weiter, eine dünne wenig.
Lernen heißt: Leitungen dicker oder dünner machen.

**Energie-Budget:** Pro Zeitschritt dürfen höchstens 16 der 256 inneren Neuronen feuern.
Wollen mehr, gewinnen die 16 am stärksten geladenen. Wie im echten Gehirn ist Energie knapp,
und die Neuronen müssen um sie konkurrieren.

**Muster:** Wir zeigen dem Netz vier Muster A, B, C und D. Ein Muster ist einfach eine Gruppe
von Eingangs-Neuronen, die gleichzeitig zufällig flackern. Dazu kommt immer etwas
Hintergrundrauschen.

---

## Wie lernt es?

**1. Hebb’sches Lernen** („Was zusammen feuert, verdrahtet sich“):
Wenn ein inneres Neuron feuert, schaut es zurück: Welche Eingänge waren *gerade eben* aktiv?
Deren Leitungen werden dicker, die Leitungen von stillen Eingängen dünner. So
„spezialisiert“ sich jedes Neuron auf ein Muster.
Ergebnis: Für jedes Muster entsteht eine feste Gruppe von etwa 60 Neuronen, die genau darauf
anspringt – eine **Assembly** (Neuronen-Team).

**2. Homöostase** (wie ein Thermostat, sehr langsam):
- Ein Neuron, das fast nie feuert, senkt seine Schwelle („ich will auch mal drankommen“).
- Ein Neuron, das ständig feuert, hebt seine Schwelle („ich mache zu viel“).
- Damit keine Leitung endlos wächst, gibt es zusätzlich eine Obergrenze für die Gesamtstärke
  aller Eingänge eines Neurons.

---

## Wie vergisst es – und wie erinnert es sich?

**Verfall:** Eine Leitung, die lange nicht benutzt wird, wird langsam dünner.

**Gefestigtes Gewicht:** Jede Leitung merkt sich, wie stark sie einmal *dauerhaft* war – so
etwas wie ihr persönlicher Rekord.

**Der Dachboden (der „Dormant Pool“):**
Wird eine früher starke Leitung zu dünn, wird sie nicht weggeworfen, sondern auf den
Dachboden gelegt – zusammen mit ihrem Rekordwert. Auf dem Dachboden leitet sie keinen Strom
mehr. Erst wenn der Dachboden voll ist, fliegt das Älteste wirklich weg.

**Wieder hervorholen (Reaktivierung über den „Schattenantrieb“):**
Problem: Wenn alle Leitungen eines Neurons auf dem Dachboden liegen, bekommt es keinen Strom
mehr und feuert nie wieder für sein altes Muster.
Lösung: Das Netz rechnet im Hintergrund aus, wie viel Strom das Neuron bekommen *würde*,
wenn die Dachboden-Leitungen noch da wären. Ist dieser „Schattenstrom“ deutlich größer als
die Schwelle (das Dreifache), holt das Netz die Leitungen mit ihrem alten Rekordwert zurück.
Rauschen reicht dafür nicht, das echte Muster schon.

**Erkundung (neue Leitungen sprießen):**
Ab und zu wächst zufällig eine neue, dünne Leitung. Wird sie genutzt und dicker, bleibt sie.
Bleibt sie lange dünn, wird sie entfernt. So probiert das Netz ständig neue Verbindungen aus.

---

## Das Experiment (A/B/A)

| Phase | Was das Netz sieht | Was passieren soll |
|---|---|---|
| 1 | A, C, D (gemischt) | A wird gelernt |
| 2 | B, C, D (A fehlt!) | B wird gelernt, A wird vergessen |
| 3 | A, B, C, D | A kommt zurück – wie schnell wird es wiedererkannt? |

C und D sind **Ablenker**. Sie sind immer dabei, damit man stets prüfen kann: Kann das Netz
A von anderen Mustern unterscheiden?

Am Ende von Phase 2 gibt es einen **Test**: A wird einmal gezeigt, ohne dass das Netz dabei
lernen darf. So sieht man, ob A wirklich vergessen wurde.

Wir vergleichen drei Varianten:
- **Pool:** vergessene Leitungen kommen auf den Dachboden (unsere Idee).
- **Löschen:** vergessene Leitungen werden weggeworfen (Vergleich).
- **Nichts:** kein Verfall, kein Dachboden – das Netz vergisst kaum (nur als Referenz).

**Zwei Arten von „Ersparnis“:**
1. **Wiederlern-Tempo:** Wie viele Zeitschritte braucht A beim zweiten Mal, bis es sicher
   erkannt wird – verglichen mit dem ersten Mal?
2. **Code-Erhalt:** Wird A beim zweiten Mal wieder von *denselben* Neuronen erkannt wie
   früher? (Wert `cos_ref`: 1 = genau dieselben, 0 = ganz andere)

---

## Was bisher herausgekommen ist

Bei klar getrennten Mustern (8 Durchläufe mit verschiedenen Zufallszahlen):

- **Der Pool funktioniert.** A wird in Phase 2 wirklich vergessen. In Phase 3 holt der Pool
  A’s altes Neuronen-Team fast sofort zurück – nach etwa 10–20 Zeitschritten des ersten
  Wiedersehens. Das Wiederlernen ist dadurch rund **100-mal schneller** als beim ersten Mal.
- **Löschen** lernt A auch wieder, aber mit einem *neuen* Team: etwa 9-mal schneller als beim
  ersten Mal, und nur ein Drittel des alten Teams macht wieder mit.
- **Pool und „Nichts“** halten den alten Code gleich gut (Gleichstand).

### Das Hauptergebnis (Version 1)

Der sauberste Test ist inzwischen dieser: 512 innere Neuronen (`main512`), Muster, die sich die
Hälfte ihrer Eingänge teilen, und eine doppelt so lange Phase 2. So ist A beim Test wirklich
vergessen – es wird nicht besser erkannt als ein Muster F, das das Netz nie gelernt hat.

- **Mit Dachboden:** A wird in Phase 3 in **8 von 8** Durchläufen wieder sicher erkannt, im
  Schnitt rund 5-mal schneller als beim ersten Lernen, und überwiegend vom alten Team.
- **Mit Löschen:** A wird in **0 von 8** Durchläufen wieder sicher erkannt – in den 100
  Präsentationen von Phase 3 schafft es das Netz nie.

Das ist genau der „Savings“-Effekt aus der Forschungsfrage: Vergessenes, aber auf dem Dachboden
Aufbewahrtes lernt sich schneller wieder.

IDF (gemeinsame Eingänge weniger zählen lassen) trennt A und B viel besser. Ob A damit
vergessen wird, lässt sich mit unserem Test aber nicht sauber messen – mit IDF sieht sogar das
nie gelernte F schon recht „wiedererkannt“ aus. Deshalb gehört IDF in Version 1 nicht zum
Hauptergebnis.

## Das offene Problem: der A/B-Zusammenstoß

Während A fehlt, sind A’s Neuronen arbeitslos. Die Homöostase senkt ihre Schwellen, und B
„besetzt“ diese Neuronen. Holt der Pool später A zurück, sitzen A und B auf denselben
Neuronen und lassen sich kaum noch auseinanderhalten.

- Je schneller die Homöostase arbeitet, desto schlimmer ist der Zusammenstoß. Ein langsamer
  Thermostat hilft also – darum ist er jetzt langsamer eingestellt (`homeo_ratio` 200 statt 100).
- Der erste Schutz für Neuronen mit Dachboden-Leitungen („reservierte Neuronen“) kam zu spät:
  Er griff erst, wenn die Leitungen schon auf dem Dachboden lagen. B hatte die Neuronen da
  schon besetzt.
- **Zweiter Versuch:** Den Schutz einschalten, sobald gefestigte Leitungen *dünner werden*.
  Das half schon deutlich, kam aber immer noch etwas zu spät: Die Leitungen werden erst
  ~3000 Zeitschritte nach der letzten Benutzung dünner, und in dieser Zeit sanken A’s
  Schwellen schon.
- **Jetziger Schutz (Standard):** Ein Neuron gilt als „vergessend“, sobald seine gefestigten
  Leitungen *nicht mehr benutzt* werden. Nach einer kurzen Wartezeit (1000 Zeitschritte – so
  lange kann es dauern, bis A ganz normal wieder an der Reihe ist) wächst der Schutz
  innerhalb von 2000 Zeitschritten auf volle Stärke. Je mehr ein Neuron vergisst, desto
  langsamer senkt es seine Schwelle. Bild: Ein Mitarbeiter in Elternzeit behält seinen
  Schreibtisch, auch wenn er gerade nicht da ist.
- **Dazu eine Untergrenze:** Ein vergessendes Neuron darf seine Schwelle nie unter 90 % des
  Werts senken, den es vorher hatte. Das ist eine feste Grenze statt „nur langsamer“.
- **Ergebnis – mit einer wichtigen Korrektur:** Zuerst sah es so aus, als sei der
  Zusammenstoß damit fast gelöst. Dann haben wir zum ersten Mal direkt gemessen, wie gut B
  gelernt wird – und B wurde **überhaupt nicht** gelernt. Der Grund: In Phase 1 sind B’s
  Eingänge still, und die Lernregel schwächt stille Eingänge jedes Mal, wenn ein Neuron
  feuert. Am Ende von Phase 1 waren B’s Leitungen praktisch auf null. B konnte niemanden
  mehr zum Feuern bringen, also auch nichts lernen. Der „Zusammenstoß“ war nur B’s
  Rauschen, das zufällig auf A’s Neuronen landete.
- **Reparatur:** Eingangs-Leitungen, die nie gefestigt wurden, fallen jetzt nicht mehr unter
  eine kleine Mindeststärke (0,03). So hat ein neues Muster immer ein bisschen Kraft. Jetzt
  lernt B ungefähr so schnell wie früher A. (Eine zweite Idee – stille Eingänge gar nicht
  mehr zu schwächen – hat B auch geholfen, aber dann wurde A in Phase 2 nicht mehr
  vergessen. Damit wäre der ganze Versuch sinnlos.)
- **Der echte Zusammenstoß:** Jetzt, wo B wirklich gelernt wird, landet B fast komplett
  (rund 90 %) auf A’s alten Neuronen – egal wie schnell der Thermostat ist und trotz Schutz.
  Es gibt nämlich **keine freien Neuronen** mehr: A, C und D belegen nach Phase 1 alle 256.
  A’s Neuronen sind die einzigen, die gerade nichts zu tun haben. Der Schwellen-Schutz hilft
  dagegen nicht, weil B seine eigenen Leitungen zu diesen Neuronen stärkt.
- **Was das für Dachboden gegen Löschen heißt:** Der Dachboden holt A’s *altes* Team sehr
  schnell zurück (rund 80-mal schneller als beim ersten Lernen) – aber genau dort wohnt
  jetzt B, also lassen sich A und B schlecht unterscheiden. Beim Löschen baut sich A ein
  *neues* Team (nur rund 7-mal schneller), das dafür von B getrennt bleibt.
- Beim **Löschen** gilt derselbe Schutz (damit sich die Varianten nur im Dachboden
  unterscheiden). Dort hilft er wenig: Ist die Leitung gelöscht, ist auch der Schutz weg.
- **Noch offen (1):** Damit B nicht auf A’s Neuronen landet, braucht das Netz entweder mehr
  Platz (mehr Neuronen oder kleinere Teams, damit freie Neuronen übrig bleiben) oder einen
  Schutz direkt an den Leitungen (vergessende Neuronen dürfen keine neuen Leitungen stärken).
- **Noch offen (2):** Wenn sich die Muster stark überschneiden (die Hälfte der Eingänge ist
  gleich), stoßen A und B weiter zusammen – auch ganz ohne Thermostat. Das liegt nicht an
  den Schwellen, sondern daran, dass die Neuronen auf die *gemeinsamen* Eingänge hören.
  Nächste Idee: Eingänge, die in vielen Mustern vorkommen, beim Lernen weniger zählen lassen,
  damit sich die Neuronen auf das Besondere eines Musters spezialisieren.

Die genauen Zahlen stehen in `RESULTS.md`.

Das ist im Kern das klassische Dilemma des Lernens: **Stabilität** (Altes behalten) gegen
**Plastizität** (Neues lernen).

---

## Selbst ausprobieren

Bauen (im Projektordner, mit dem CLion-Build):

```
cmake --build cmake-build-release
```

Ein normaler Lauf (4 Muster gemischt):

```
cmake-build-release/Jarhead.exe
```

Die Hauptkonfiguration (512 innere Neuronen, gleiches Energie-Budget von 16 – so bleiben
freie Neuronen für neue Muster übrig):

```
cmake-build-release/Jarhead.exe --preset=main512 --protocol=1
```

Das A/B/A-Experiment:

```
cmake-build-release/Jarhead.exe --protocol=1
```

Mit „Löschen“ statt Dachboden:

```
cmake-build-release/Jarhead.exe --protocol=1 --forget_mode=1
```

Alle Einstellungen mit Erklärung anzeigen:

```
cmake-build-release/Jarhead.exe --help
```

Ganze Messreihe (8 Durchläufe pro Einstellung, dauert ein paar Minuten):

```
bash scripts/homeo_sweep.sh cmake-build-release/Jarhead.exe results 8
```

Die Ergebnisse landen als CSV-Dateien im Ordner `results/`
(`..._ticks.csv`: ein Eintrag pro Zeitschritt, `..._presentations.csv`: einer pro gezeigtem
Muster).

---

## Welche Datei macht was?

| Datei | Aufgabe |
|---|---|
| `src/main.c` | Startet alles und druckt die Zusammenfassung |
| `src/config.c/.h` | Alle Einstellungen an einem Ort (mit Standardwerten) |
| `src/network.c/.h` | Neuronen, Leitungen, ein Zeitschritt, Energie-Budget |
| `src/learning.c/.h` | Hebb’sches Lernen |
| `src/homeostasis.c/.h` | Thermostat (Schwellen, Obergrenze, Schutz) |
| `src/dormant_pool.c/.h` | Verfall, Dachboden, Schattenantrieb, Zurückholen |
| `src/exploration.c/.h` | Neue Leitungen sprießen lassen, unnütze entfernen |
| `src/experiment.c/.h` | Muster, Ablauf (A/B/A), alle Messungen |
| `src/csv_log.c/.h` | Ergebnisse als CSV schreiben |
| `src/rng.c/.h` | Zufallszahlen (gleicher Startwert = gleiches Ergebnis) |
| `scripts/` | Messreihen über viele Durchläufe und deren Auswertung |

## Die wichtigsten Stellschrauben

| Einstellung | Bedeutung | Standard |
|---|---|---|
| `k_winners` | Wie viele Neuronen pro Schritt feuern dürfen | 16 |
| `forget_mode` | 0 = nichts entfernen, 1 = löschen, 2 = Dachboden | 2 |
| `homeo_ratio` | Wie langsam der Thermostat ist (größer = langsamer) | 200 |
| `shadow_frac` | Wie stark der Schattenstrom sein muss, um zurückzuholen | 3 |
| `protect_w` | Stärke des Schutzes für Neuronen, die gerade etwas vergessen | 0.5 |
| `protect_src` | Was als „Vergessen“ zählt: 0 = nur Dachboden, 1 = dünner werdende Leitungen, 2 = nicht mehr benutzte Leitungen | 2 |
| `protect_floor` | Untergrenze: Schwelle eines vergessenden Neurons nie unter diesem Anteil des alten Werts | 0.9 |
| `target_rate` | Wie oft ein Neuron im Schnitt feuern soll (0 = automatisch passend zum Energie-Budget) | 0 (auto) |
| `w_in_floor` | Mindeststärke für nie gefestigte Eingangs-Leitungen (damit neue Muster lernbar bleiben) | 0.03 |
| `explore` | Neue Leitungen sprießen lassen (1) oder nicht (0) | 1 |
| `pattern_overlap` | Wie sehr sich die Muster überschneiden (0 = gar nicht) | 0 |
| `seed` | Startwert für den Zufall | 1 |
