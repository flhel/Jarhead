# Jarhead – Glossar

Begriffe aus `ERKLAERUNG.md`, `RESULTS.md` und dem Code, erklärt für Entwickler:innen, die
Java und etwas C kennen, aber keine Neurowissenschaft. Die Begriffe sind nach Thema
gruppiert und innerhalb jeder Gruppe alphabetisch sortiert.

Jeder Eintrag hat diese Teile, soweit sie passen:
- **Einstellung:** der Kommandozeilen-Parameter (`--name=wert`) und sein aktueller Standardwert;
- **Im Code:** Datei und Funktion;
- **Warum / Beleg:** wozu es das gibt, und welches Experiment die Wirkung gezeigt hat.

Verweise auf Experimente nennen den Abschnitt in `RESULTS.md`:

| Kürzel | Abschnitt in `RESULTS.md` |
|---|---|
| **[R1]** | „Protection by forgotten consolidated weight (`protect_src`)“ |
| **[R2]** | „Protection from disuse (`protect_src=2`) and threshold floor (`protect_floor`)“ |
| **[R3]** | „B learning and the corrected A/B collision“ |
| **[R4]** | „Capacity, synapse-level protection, auto target_rate, IDF“ |
| **[R5]** | „Main configuration `main512`; IDF with relative consolidation“ |
| **[R6]** | „Novel-pattern fade test, phase-2 length and input floor under IDF“ |
| **[R7]** | „What keeps A alive under IDF“ |
| **[R8]** | „v1 result, IDF fade criteria, input-only protection“ |
| **[R9]** | „Ablation table (main512)“ |
| **[R10]** | „Continual learning (protocol 2)“ |

Ältere Messungen (Schritte 1–5b, vor `RESULTS.md`) stehen als Kommentar direkt im Code;
dann ist die Datei angegeben.

Alle Standardwerte zeigt auch `cmake-build-release/Jarhead.exe --help`.

---

## 1. Netz-Grundlagen

### Assembly (Neuronen-Team)
Eine Gruppe innerer Neuronen, die zuverlässig zusammen auf ein bestimmtes Muster anspringt –
das „Wort“, mit dem das Netz ein Muster bezeichnet. Wie ein Team in einer Firma, das immer
dann zusammenkommt, wenn ein bestimmter Kunde anruft. Jarhead misst Assemblies, indem es
zählt, welche Neuronen bei welchem Muster wie oft feuern.
- **Im Code:** `src/experiment.c` – `close_window()` (bevorzugtes Muster und SI pro Neuron), `evaluate()`.
- **Warum:** Ohne Assemblies gibt es nichts, was man wiedererkennen oder vergessen könnte; sie sind die Messgröße fast aller Experimente.

### Eingangs-Neuron (input)
Eines der 64 „Augen“ des Netzes. Es lernt nichts selbst, sondern flackert zufällig: oft,
wenn es zum gerade gezeigten Muster gehört, selten (Rauschen) sonst.
- **Einstellung:** `--n_input` (64), `--input_rate` (0.2 pro Tick, wenn aktiv), `--input_noise` (0.01 pro Tick sonst).
- **Im Code:** `src/experiment.c` – `make_patterns()`, `experiment_input()`; `src/network.c` – `network_step()`.

### Feuern / Spike
Ein kurzer Impuls, den ein Neuron aussendet, wenn seine Ladung die Schwelle erreicht. Danach
ist es wieder „leer“. Im Code ist ein Spike einfach `spiked[i] = 1` für diesen Tick plus ein
Eintrag in der Liste `spike_list` (das ist der „address-event“-Stil: es werden Nummern
verschickt, keine Zeiger).
- **Im Code:** `src/network.c` – `emit_spike()`, `network_step()`.

### Inneres Neuron (hidden)
Die Neuronen, in denen gelernt wird – 256 im Standard, 512 in `main512`. Sie bekommen Strom von
Eingangs-Neuronen und voneinander und konkurrieren ums Feuern.
- **Einstellung:** `--n_hidden` (256; `main512`: 512).
- **Im Code:** `src/network.c`, `src/network.h` – Struktur `Neurons`.

### LIF-Neuron (Leaky Integrate-and-Fire)
Das Neuronen-Modell von Jarhead: ein Akku, der eingehenden Strom aufsammelt („integrate“), sich
jeden Tick ein wenig von selbst entlädt („leaky“) und feuert, sobald er die Schwelle erreicht
(„fire“). Danach wird die Ladung auf `v_reset` gesetzt. Einfach, schnell und für dieses
Experiment ausreichend.
- **Einstellung:** `--v_decay` (0.9: Anteil der Ladung, der pro Tick bleibt), `--v_thresh` (1.0: Anfangsschwelle), `--v_reset` (0).
- **Im Code:** `src/network.c` – `network_step()`.

### Membranpotential
Die aktuelle „Ladung“ des Akkus eines Neurons (`v[i]`). Feuert das Neuron, wenn `v` die
Schwelle überschreitet.
- **Einstellung:** `--v_decay` (0.9).
- **Im Code:** `src/network.h` – `Neurons.v`; `src/network.c` – `network_step()`.

### Präsentation und Pause (presentation, gap)
Ein Muster wird 200 Ticks lang gezeigt (Präsentation), danach folgen 100 Ticks mit nur
Rauschen (Pause), dann das nächste Muster. Viele Messungen werden pro Präsentation gemacht.
- **Einstellung:** `--present_ticks` (200), `--gap_ticks` (100), `--pattern_order` (1 = zufällige Reihenfolge je Runde).
- **Im Code:** `src/experiment.c` – `experiment_input()`, `experiment_observe()`.

### Refraktärzeit (refractory period)
Nach einem Spike bleibt ein Neuron kurz „taub“: Eingehender Strom geht verloren, es kann nicht
gleich wieder feuern. Wie ein Fotoblitz, der erst nachladen muss.
- **Einstellung:** `--refractory` (2 Ticks).
- **Im Code:** `src/network.c` – `network_step()`.
- **Warum:** Verhindert, dass ein einzelnes Neuron jeden Tick feuert und das Budget allein verbraucht.

### Rekurrente Synapse (hidden → hidden)
Eine Leitung von einem inneren Neuron zu einem anderen. So können Neuronen einer Assembly
sich gegenseitig anstoßen.
- **Einstellung:** `--p_recurrent` (0.05; `main512`: 0.025), `--w_rec_min`/`--w_rec_max` (0.05/0.2 Anfangsgewicht), `--a_plus_rec`/`--a_minus_rec` (0.010/0.024).
- **Im Code:** `src/network.c` – `network_init()`; `src/learning.c` – `learning_stdp()`.
- **Warum / Beleg:** LTD ist hier absichtlich stärker als LTP: Mit gleichen Raten hielten sich 215 von 256 Neuronen ohne jeden Eingang gegenseitig dauerhaft am Feuern (Kommentar in `src/learning.h`).

### Schwelle (threshold)
Die Ladung, ab der ein Neuron feuert. Sie ist pro Neuron verschieden und wird von der
Homöostase langsam verstellt (siehe „Adaptive Schwelle“).
- **Einstellung:** `--v_thresh` (1.0 Startwert), `--thr_min` (0.2), `--thr_max` (5.0).
- **Im Code:** `src/network.h` – `Neurons.threshold`; `src/homeostasis.c` – `homeostasis_step()`.

### Seed
Startwert für den Zufallsgenerator. Gleicher Seed + gleiche Einstellungen = exakt gleicher
Lauf. Messreihen nutzen 8 Seeds, um Zufallsschwankungen zu sehen (`±` in den Tabellen ist die
Standardabweichung über die Seeds).
- **Einstellung:** `--seed` (1).
- **Im Code:** `src/rng.c`; getrennte Zufalls-Ströme für Verdrahtung, Eingang und Erkundung (`src/main.c`).

### Synapse (Leitung) und Gewicht
Eine gerichtete Verbindung von einem Neuron („pre“) zu einem anderen („post“) mit einer
Stärke, dem Gewicht `w`. Feuert „pre“, bekommt „post“ im nächsten Tick `w` an Strom dazu.
Im Code liegen alle Synapsen in einem flachen Array; jedes Neuron besitzt einen Block von
`max_out` Plätzen für seine ausgehenden Leitungen (Hinzufügen und Entfernen sind O(1),
ohne `malloc`).
- **Einstellung:** `--max_out` (160; `main512`: 320), `--p_input` (0.5).
- **Im Code:** `src/network.h` – `Synapse`, `Synapses`; `src/network.c` – `network_add_synapse()`, `network_remove_synapse()`.

### Synapse: Eingangs-Synapse (input → hidden)
Eine Leitung von einem Eingangs-Neuron zu einem inneren Neuron. Über diese Leitungen lernt das
Netz, welche Eingänge zu welchem Muster gehören.
- **Einstellung:** `--p_input` (0.5), `--w_in_min`/`--w_in_max` (0.05/0.15 Anfangsgewicht).
- **Im Code:** `src/network.c` – `network_init()`; `src/learning.c` – `post_triggered()`.

### Tick
Ein Zeitschritt der Simulation. In jedem Tick: Eingänge flackern, Strom wird verteilt,
Neuronen feuern (höchstens k), dann wird gelernt. Ein Standardlauf hat 60 000 Ticks, das
A/B/A-Protokoll 78 000.
- **Einstellung:** `--n_ticks` (60000; bei `--protocol=1` automatisch aus den Phasen berechnet).
- **Im Code:** `src/main.c` – Hauptschleife.

---

## 2. Konkurrenz und Platz

### Budget-Grenze (budget limit)
Die höchste mittlere Feuerrate, die das Energie-Budget überhaupt erlaubt:
k / n_hidden × Präsentationszeit / (Präsentation + Pause). Bei k = 16, 256 Neuronen: 0.042.
Liegt die Zielrate darüber, kann kein Neuron sie erreichen, und alle Schwellen sinken immer
weiter.
- **Im Code:** `src/main.c` (Warnung und automatische Zielrate).
- **Beleg:** k = 8 mit fester Zielrate 0.03 lag über der Grenze (0.021) – 14–22 Neuronen blieben stumm; mit automatischer Zielrate nur 1–3 [R2], [R4].

### Energie-Budget (k, k-winners-take-all)
Pro Tick dürfen höchstens k innere Neuronen feuern. Wollen mehr, gewinnen die k, die am
weitesten über ihrer Schwelle liegen. Wie ein Wettbewerb um wenige Redezeit-Slots – so müssen
sich Neuronen spezialisieren, statt dass alle auf alles reagieren.
- **Einstellung:** `--k_winners` (16; 0 = kein Budget).
- **Im Code:** `src/network.c` – `select_winners()`, `compare_candidates()`, `network_step()`.
- **Beleg:** Kapazitätstest: Mit gleichem k-Anteil (512 Neuronen, k = 32) werden die Assemblies nur doppelt so groß; mit gleichem absolutem k (512, k = 16) bleiben ~20 Neuronen frei [R4].

### Freie Neuronen (free neurons, `n_free`)
Innere Neuronen, die am Ende von Phase 1 für kein Muster selektiv sind (kein bevorzugtes
Muster mit SI > 0.5). Nur sie könnten ein neues Muster aufnehmen, ohne einem alten Platz
wegzunehmen.
- **Im Code:** `src/main.c` – `mark_free_neurons()`; RESULT-Feld `n_free`.
- **Warum / Beleg:** Im 256er-Netz gibt es praktisch keine (0–1): A, C und D belegen alles, darum landet B auf A’s Neuronen [R3]. In `main512` bleiben ~20 frei (Überlappung 0), ~120 bei Überlappung 0.5 [R4], [R5].

### Kapazität (capacity)
Wie viele Muster das Netz unterbringen kann, ohne dass sie sich die Neuronen teilen müssen.
Hängt vor allem davon ab, wie groß eine Assembly im Verhältnis zur Netzgröße ist (also von k
und n_hidden), nicht von der Zielrate.
- **Einstellung:** `--n_hidden`, `--k_winners`; Voreinstellung `--preset=main512`.
- **Beleg:** [R4] „Capacity“ – 512/k = 32 ändert nichts, 512/k = 16 hebt die A-gegen-B-Trennung von 0.27 auf 0.78.

### Kandidat und loser_keep
Ein Neuron, das in diesem Tick die Schwelle überschritten hat, ist ein Kandidat. Verliert es
im Budget-Wettbewerb, behält es einen Teil seiner Ladung (`loser_keep`) – es hat dann im
nächsten Tick gute Chancen.
- **Einstellung:** `--loser_keep` (0.5; 1 = alles behalten, 0 = wie nach einem Spike zurücksetzen, nur ohne Spike).
- **Im Code:** `src/network.c` – `network_step()`.
- **Warum:** Ohne Rest-Ladung würden knapp unterlegene Neuronen ihre ganze Arbeit verlieren; mit voller Ladung gewännen immer dieselben.

### Selektivitätsindex (SI) und bevorzugtes Muster
Wie stark ein Neuron ein Muster den anderen vorzieht: (Antwort auf das Lieblingsmuster −
mittlere Antwort auf die anderen) / (Summe der beiden). 1 = reagiert nur auf ein Muster,
0 = auf alle gleich. SI > 0.5 gilt als „selektiv“. Gemessen in Fenstern von 5 Runden; „die
anderen“ sind nur Muster, die im Fenster auch gezeigt wurden (seit [R10] – vorher zählte z. B.
B in Phase 1 mit Antwort 0 mit, was jeden SI aufblähte; dadurch waren die früheren Zahlen für
freie Neuronen zu niedrig und für „B landet auf A’s Neuronen“ zu hoch).
- **Im Code:** `src/experiment.c` – `close_window()` (`pref[]`, `si[]`).
- **Warum:** Grundlage für „A’s Original-Team“ (`orig_a`) und für „freie Neuronen“.

### Ungeschützte Neuronen (unprotected, `unprot_probe`)
Innere Neuronen, die zum Zeitpunkt des Tests gar kein Schutzgewicht haben, also voll für neue
Muster rekrutierbar sind. Eine Kapazitäts-Kennzahl des Schutzes: Werden es zu wenige, kann
nichts Neues mehr gelernt werden.
- **Im Code:** `src/main.c` – `count_protection()`; Spalte `unprotected` in `scripts/aba_agg.awk`.
- **Beleg:** Disuse-Schutz senkt sie im 256er-Netz von ~165 auf ~125 [R2].

---

## 3. Lernen

### Diehl & Cook
Die Quelle der Eingangs-Lernregel (Diehl & Cook 2015, ein bekanntes Spiking-Netz für
unüberwachtes Lernen). Siehe „Post-getriggerte Eingangsregel“.

### Eingangs-Untergrenze (input floor, `w_in_floor`)
Eingangs-Synapsen, die nie gefestigt wurden, fallen nie unter eine kleine Mindeststärke.
So hat ein Muster, das das Netz noch nie gesehen hat, immer etwas Kraft, um Neuronen
anzustoßen – wie ein Grundrauschen an Aufmerksamkeit für alles Neue. Gefestigte Synapsen
dürfen weiter darunter fallen (sonst gäbe es kein Vergessen).
- **Einstellung:** `--w_in_floor` (0.03; 0 = aus).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()` (einmal pro Pflege-Durchgang).
- **Warum / Beleg:** Ohne sie wurde B **nie** gelernt: B’s Eingänge waren in Phase 1 still und wurden auf ~0.001 abgeschwächt. Mit ihr lernt B in 8/8 Läufen [R3]. Nebenwirkung: nie gefestigte Eingangs-Synapsen sitzen genau auf `dormant_thresh` und werden nicht mehr beschnitten. Mit IDF zusammen hält sie A am Leben (siehe IDF) [R4], [R5].

### Eingangs-Untergrenze, relativ (`w_in_floor_rel`)
Variante der Eingangs-Untergrenze: Jedes Neuron bekommt seine eigene Untergrenze, nämlich
`w_in_floor_rel` × das mittlere Gewicht seiner Eingangs-Leitungen, aber nie mehr als
`w_in_floor`. Lernt ein Neuron nur kleine Gewichte (wie mit IDF), sinkt seine Untergrenze mit;
freie Neuronen behalten die volle Untergrenze, damit neue Muster lernbar bleiben.
- **Einstellung:** `--w_in_floor_rel` (0 = aus).
- **Im Code:** `src/dormant_pool.c` – `update_in_floor()`, `memory_maintenance()`.
- **Warum / Beleg:** Mit IDF lagen gelernte Gewichte (~0.05) kaum über der festen Untergrenze (0.03), sodass Vergessen kaum etwas wegnehmen konnte [R5]. Ergebnis: Weder die relative noch eine niedrigere feste Untergrenze lässt A nach dem neuen Test verblassen – die Untergrenze ist nicht der Grund [R6]. Bleibt aus.

### IDF-Gewichtung (`idf_ref`, `idf_mode`, `idf_alpha`)
Idee aus der Textsuche („inverse document frequency“): Ein Wort, das in jedem Text vorkommt,
sagt wenig darüber, worum es geht. Genauso sagt ein Eingang, der in jedem Muster aktiv ist,
wenig darüber, *welches* Muster gerade da ist. Jedes Eingangs-Neuron merkt sich, in welchem
Anteil der letzten Präsentationen es aktiv war; daraus ergibt sich der Faktor
min(1, idf_ref / Häufigkeit).
- **Einstellung:** `--idf_ref` (0 = aus; getestet 0.34 und 0.2), `--idf_mode` (0), `--idf_alpha` (0.05 pro Präsentation).
- **Im Code:** `src/learning.c` – `idf_factor()`, `idf_observe()`, `post_triggered()`; Struktur `InputIdf` in `src/learning.h`.
- **Modus 0 („LTP skalieren“):** Gemeinsame Eingänge wachsen nur langsamer. Beleg: keine Wirkung, weil sie nie still sind und trotzdem das Maximum erreichen [R4].
- **Modus 1 („Trace-Variante“):** Der Faktor wird auf die Spur des Eingangs in der Lernregel angewandt, sodass gemeinsame Eingänge unter `post_target` fallen und *geschwächt* werden. Beleg: bei Überlappung 0.5 steigt die A-gegen-B-Trennung von 0.11 auf 0.63 (256er-Netz) bzw. 0.31 auf 0.76 (`main512`) – aber A wird in Phase 2 nicht mehr vergessen [R4], [R5]. Deshalb aus.

### LTD (Long-Term Depression)
Eine Synapse wird schwächer. In der Paar-Regel: wenn „post“ *vor* „pre“ gefeuert hat (falsche
Reihenfolge, „pre“ kann es nicht verursacht haben). In der Eingangsregel: wenn „post“ feuert
und der Eingang gerade still war.
- **Einstellung:** `--a_minus` (0.012, Eingänge bei `input_rule` 0), `--a_minus_rec` (0.024, rekurrent).
- **Im Code:** `src/learning.c` – `learning_stdp()`, `post_triggered()`.

### LTP (Long-Term Potentiation)
Eine Synapse wird stärker, weil „pre“ kurz *vor* „post“ gefeuert hat – „pre“ hat „post“
vermutlich mit angestoßen. Das ist Hebbs Regel: „Was zusammen feuert, verdrahtet sich.“
- **Einstellung:** `--a_plus` (0.010), `--a_plus_rec` (0.010), `--eta_post` (0.001, Eingangsregel).
- **Im Code:** `src/learning.c` – `learning_stdp()`, `post_triggered()`.

### ltd_gate (verworfen)
Versuch, B lernbar zu machen: Eingänge werden nur so stark geschwächt, wie sie in letzter Zeit
über dem Rauschen aktiv waren. B lernte damit sogar schneller – aber A’s Eingänge wurden in
Phase 2 auch nicht mehr geschwächt, A wurde kaum vergessen (2/8 Läufe), und der Versuch war
damit wertlos.
- **Einstellung:** `--ltd_gate` (0 = aus).
- **Im Code:** `src/learning.c` – `post_triggered()`.
- **Beleg:** [R3] „Two fixes“.

### Post-getriggerte Eingangsregel (input_rule 1)
Die Lernregel für Eingangs-Synapsen: Gelernt wird nur, wenn das *innere* Neuron feuert. Dann
ändert sich jede Eingangs-Synapse um eta_post × (Spur des Eingangs − post_target): Eingänge,
die gerade aktiv waren, wachsen; stille schrumpfen. So „spezialisiert“ sich ein Neuron auf
die Eingänge seines Musters.
- **Einstellung:** `--input_rule` (1; 0 = Paar-STDP), `--eta_post` (0.001), `--post_target` (0.4).
- **Im Code:** `src/learning.c` – `post_triggered()`.
- **Warum / Beleg:** Sie ist die Ursache dafür, dass ein nie gezeigtes Muster (B) seine Eingänge verlor – stille Eingänge werden bei jedem Spike geschwächt [R3].

### rate_avg (gleitende Feuerrate)
Eine langsam nachgezogene Feuerrate pro Neuron (etwa über die letzten 500 Ticks). Die
Homöostase vergleicht sie mit der Zielrate.
- **Einstellung:** `--rate_alpha` (0.002, ≈ 1/500 Ticks).
- **Im Code:** `src/network.c` – `network_step()`, Schritt 6.

### Spur (trace)
Ein kleines „Gedächtnis“ pro Neuron, wann es zuletzt gefeuert hat: springt bei einem Spike um
1 und klingt dann pro Tick auf 80 % ab. Die Lernregeln schauen auf die Spur, um zu wissen, ob
ein Neuron „gerade eben“ aktiv war. Ein Eingang mit Rate 0.2 hat im Mittel eine Spur von etwa
1.0, ein Rausch-Eingang etwa 0.05.
- **Einstellung:** `--trace_decay` (0.8), `--stdp_trace_min` (0.01, kleinere Spuren werden übersprungen).
- **Im Code:** `src/network.h` – `Neurons.trace`; `src/learning.c`.

### STDP (Spike-Timing-Dependent Plasticity)
Oberbegriff für Lernregeln, bei denen die *Reihenfolge* der Spikes entscheidet: „pre“ vor
„post“ → stärker (LTP), „post“ vor „pre“ → schwächer (LTD). Zwei Varianten: additiv mit
Kappung (Standard) und mit „weichen Grenzen“.
- **Einstellung:** `--learn` (1), `--stdp_soft` (0 = additiv).
- **Im Code:** `src/learning.c` – `learning_stdp()`; Beschreibung in `src/learning.h`.
- **Warum:** Additiv lässt Synapsen konkurrieren; mit weichen Grenzen driften alle Gewichte zum selben Wert (Kommentar in `src/learning.h`).

### w_max (Gewichtsobergrenze)
Kein Gewicht wird größer als dieser Wert. Muss klar unter der Schwelle liegen, damit nie eine
einzelne Leitung allein ein Neuron zum Feuern bringt.
- **Einstellung:** `--w_max` (0.3).
- **Im Code:** überall, wo Gewichte geändert werden (`src/learning.c`, `src/homeostasis.c`, `src/dormant_pool.c`).

---

## 4. Homöostase (der „Thermostat“)

### Adaptive Schwelle (adaptive threshold)
Jedes innere Neuron verstellt seine Schwelle langsam: Feuert es seltener als die Zielrate,
sinkt sie („ich will auch mal drankommen“); feuert es öfter, steigt sie. So bekommen stumme
Neuronen eine neue Chance, und übereifrige werden gebremst.
- **Einstellung:** `--homeostasis` (1), `--eta_thr` (0.05: Schwelle += eta × (Rate − Ziel)), `--thr_min`/`--thr_max` (0.2/5.0).
- **Im Code:** `src/homeostasis.c` – `homeostasis_step()`, Teil 1.
- **Warum / Beleg:** Belebt „tote“ Neuronen; beim k = 8-Test senkt sie die stummen Neuronen von 31–42 (aus) auf 1–3 (mit automatischer Zielrate) [R2], [R4]. Sie ist aber auch der Grund, warum A’s arbeitslose Neuronen für B attraktiv wurden – daher der Schutz (Abschnitt 6).

### homeo_ratio
Wie viel langsamer die Homöostase arbeitet als das Lernen: Sie läuft nur einmal alle
`homeo_ratio` Ticks (Lernen läuft jeden Tick). Größer = langsamer, ruhiger Thermostat.
- **Einstellung:** `--homeo_ratio` (200).
- **Im Code:** `src/homeostasis.c` – `homeostasis_step()` (erste Zeilen).
- **Beleg:** Wurde von 100 auf 200 gesetzt, weil der damals gemessene Zusammenstoß mit langsamerem Thermostat kleiner war [R1]. Nach der Korrektur [R3] hilft langsamer nicht mehr gegen B auf A’s Neuronen; mit 200 bleiben beim k = 8-Test mehr Neuronen stumm als mit 100, mit automatischer Zielrate aber nur 1–3 [R2], [R4].

### Ruhige / stumme Neuronen (quiet neurons, „tote“ Neuronen)
Innere Neuronen, deren Feuerrate unter 10 % der Zielrate liegt. Ein gesundes Netz hat davon
wenige.
- **Im Code:** `src/network.c` – `network_stats()` (`quiet_neurons`); Spalte in `_ticks.csv`.
- **Beleg:** „k = 8-Test“ in [R2] und [R4].

### Synaptische Skalierung (synaptic scaling)
Die Summe aller Eingangsgewichte eines Neurons wird langsam auf einen Zielwert gezogen
(multiplikativ, alle Leitungen gleich stark). Wie ein Haushaltsbudget: Wird eine Leitung
dicker, werden die anderen etwas dünner. Im Standard („Decke“) wird nur nach unten skaliert.
- **Einstellung:** `--eta_scale` (0.1), `--scale_target` (0 = Startsumme behalten), `--scale_mode` (1 = nur abwärts), `--scale_recurrent` (0 = nur Eingangs-Synapsen).
- **Im Code:** `src/homeostasis.c` – `homeostasis_step()`, Teil 2; `sum_incoming()`.
- **Warum:** Verhindert endloses Wachstum. Nur abwärts, weil Hochskalieren den Verfall rückgängig machen würde; ohne rekurrente Synapsen, weil sonst gelöschtes rekurrentes Gewicht in die Eingänge zurückgefüllt wurde (Kommentare in `src/homeostasis.c`/`.h`).

### Zielrate (target_rate, automatisch: target_frac)
Die Feuerrate, die die Homöostase für jedes Neuron anstrebt. Standard ist „automatisch“: ein
fester Anteil (`target_frac`) der Budget-Grenze, damit die Zielrate mit k und Netzgröße
mitwächst bzw. -schrumpft.
- **Einstellung:** `--target_rate` (0 = automatisch; ergibt 0.03 im Standardnetz, 0.015 in `main512`), `--target_frac` (0.72).
- **Im Code:** `src/main.c` (Auflösung von „automatisch“ vor dem Lauf); `src/homeostasis.c`.
- **Beleg:** 0.72 gibt im Standardnetz bitgenau den alten Wert 0.03. Beim k = 8-Test: feste 0.03 → 14–22 stumme Neuronen, automatisch → 1–3. Kleinere Anteile (0.5, 0.35) schaffen im 256er-Netz keine freien Neuronen [R4].

---

## 5. Gedächtnis: Verfall, Dachboden, Zurückholen

### Dormant Pool („Dachboden“)
Wird eine gefestigte Synapse zu schwach, wird sie nicht gelöscht, sondern mit ihrem
gefestigten Gewicht in den Pool gelegt. Dort leitet sie keinen Strom, aber sie kann
zurückgeholt werden. Wie Sachen auf dem Dachboden: aus dem Weg, aber nicht weggeworfen.
Intern ein festes Array mit Listen pro Ziel- und Quell-Neuron (Verknüpfung per Index).
- **Einstellung:** `--forget_mode` (2 = Pool; 1 = löschen; 0 = nichts entfernen), `--pool_capacity` (4096; `main512`: 8192), `--dormant_thresh` (0.03).
- **Im Code:** `src/dormant_pool.c` – `pool_store()`, `pool_remove()`, `memory_maintenance()`; Beschreibung in `src/dormant_pool.h`.
- **Warum / Beleg:** Kern der Forschungsfrage. Mit Pool lernt das Netz A rund 60–115-mal schneller wieder als beim ersten Mal und mit denselben Neuronen (cos_ref ~0.9); mit Löschen nur ~7–9-mal und mit neuem Team [R3], [R5].

### Eviction (Verdrängen)
Ist der Pool voll, wird die *älteste* Spur endgültig gelöscht, um Platz für eine neue zu
machen.
- **Einstellung:** `--pool_capacity` (4096; `main512`: 8192).
- **Im Code:** `src/dormant_pool.c` – `pool_store()`.
- **Beleg:** Im Dauer-Lern-Test mit Rückkehr entscheidet genau das über die Ersparnis: Muster,
  deren Spuren noch im Pool liegen, kommen schnell und mit altem Code zurück; Muster, deren
  Spuren verdrängt wurden (Pool auf 2048 verkleinert), lernen so langsam wie beim Löschen [R10].

### Gefestigt (consolidated) und relative Festigung (`cons_rel`, `cons_min`)
Eine Synapse gilt als gefestigt, wenn ihr Rekordwert `w_peak` hoch genug ist. Nur gefestigte
Synapsen können auf den Dachboden; nie gefestigte bleiben schwach aktiv (oder werden
beschnitten). Standard ist eine feste Grenze (`pool_min_peak`); die *relative Festigung*
vergleicht stattdessen mit der stärksten Synapse desselben Neurons (mindestens `cons_min`).
- **Einstellung:** `--pool_min_peak` (0.2), `--cons_rel` (0 = aus), `--cons_min` (0.15).
- **Im Code:** `src/dormant_pool.h` – `pool_consolidated()`; `src/dormant_pool.c` – `update_cons_thr()`.
- **Warum / Beleg:** Mit IDF blieben die gelernten Gewichte klein, kaum etwas wurde gefestigt. Relative Festigung bringt das zurück (224 → 916 gefestigte Synapsen), aber A wird trotzdem nicht vergessen [R5].

### Pflege-Durchgang (maintenance pass)
Alle `decay_interval` Ticks geht das Netz einmal über alle Synapsen: Rekordwert nachziehen,
Verfall, Untergrenze, Beschneiden, auf den Dachboden legen, Schutzgewicht berechnen.
- **Einstellung:** `--decay_interval` (10).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()`.

### Pruning (Beschneiden)
Endgültiges Löschen einer Synapse, die nie gefestigt wurde und lange (Probezeit) schwach
geblieben ist. Gefestigte Synapsen werden nie beschnitten, sie gehen auf den Dachboden.
- **Einstellung:** `--probation_ticks` (20000), `--explore` (1).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()`.
- **Warum:** Hält das Netz schlank, damit Erkundung immer wieder Platz findet. Mit `w_in_floor` werden nie gefestigte Eingangs-Synapsen nicht mehr beschnitten [R3].

### pool_min_peak
Die feste Grenze, ab der eine Synapse als gefestigt gilt. Muss über dem größten Anfangsgewicht
liegen.
- **Einstellung:** `--pool_min_peak` (0.2).
- **Beleg:** Mit 0.06 „kreisten“ Synapsen endlos (abgeschwächt → Dachboden → zurückgeholt → wieder abgeschwächt; ~35 000 Ereignisse je 60 000 Ticks); mit 0.2 nur ~50 (Kommentar in `src/dormant_pool.h`). Dieses Kreisen heißt im Text „Churn“.

### Reaktivierung (Zurückholen)
Eine Spur auf dem Dachboden wird wieder zu einer aktiven Synapse mit ihrem alten gefestigten
Gewicht. Ist der Platzblock des Quell-Neurons voll, verdrängt sie dessen schwächste aktive
Synapse, sofern diese schwächer ist („displaced“; ist die verdrängte gefestigt, geht sie
ihrerseits auf den Dachboden).
- **Einstellung:** `--react_trigger` (1 = Schattenantrieb; 0 = beim Feuern des Ziel-Neurons), `--react_scale` (1.0 × w_peak), `--react_trace_min` (0.3: „pre war gerade aktiv“).
- **Im Code:** `src/dormant_pool.c` – `reactivate_entry()`, `memory_reactivate()`.

### Rekordwert (w_peak)
Ein langsamer „persönlicher Rekord“ jeder Synapse: Er steigt nur, wenn das Gewicht eine Weile
höher liegt, und fällt nie. So merkt sich die Synapse, was sie einmal gelernt hatte, auch wenn
ihr aktuelles Gewicht schon verfallen ist.
- **Einstellung:** `--consolidation_rate` (0.002 pro Pflege-Durchgang).
- **Im Code:** `src/network.h` – `Synapse.w_peak`; `src/dormant_pool.c` – `memory_maintenance()`.

### Schattenantrieb (shadow drive), shadow_frac, shadow_ref
Problem: Liegen alle Leitungen eines Neurons auf dem Dachboden, bekommt es keinen Strom und
feuert nie wieder für sein altes Muster – also würde nie etwas zurückgeholt. Lösung: Das Netz
rechnet mit, wie viel Strom das Neuron *bekäme*, wenn die Dachboden-Leitungen noch da wären
(ein „Schatten-Akku“). Erreicht das ein Vielfaches (`shadow_frac`) der Schwelle, werden die
Spuren zurückgeholt. `shadow_ref` legt fest, welche Schwelle zählt: die heutige oder die beim
Einlagern gespeicherte.
- **Einstellung:** `--react_trigger` (1), `--shadow_frac` (3), `--shadow_ref` (1 = gespeicherte Schwelle).
- **Im Code:** `src/dormant_pool.c` – `trigger_shadow()`.
- **Beleg:** shadow_frac 1 ließ Rauschen A 339-mal zurückholen, 3 keinmal; mit der heutigen Schwelle holte Rauschen bei schneller Homöostase 295–452 Spuren zurück (Kommentar in `src/dormant_pool.h`). Fehlalarme während Phase 2 heißen in den Tabellen `react_whld` (sollte 0 sein) [R1].

### Sprossen / Erkundung (sprouting, exploration)
Zufällig wächst ab und zu eine neue, dünne Leitung zwischen zwei noch nicht verbundenen
Neuronen. Wird sie benutzt und dicker, bleibt sie („survived“); bleibt sie lange dünn, wird
sie beschnitten. So probiert das Netz ständig neue Verbindungen aus.
- **Einstellung:** `--explore` (1), `--sprout_rate` (0.2 pro Tick; `main512`: 0.4), `--sprout_w` (0.05), `--probation_ticks` (20000).
- **Im Code:** `src/exploration.c` – `explore_step()`; Schicksal in `src/dormant_pool.c` – `memory_maintenance()`.

### Verfall (decay)
Eine Synapse, die lange nicht benutzt wurde (kein gemeinsames Feuern von pre und post), wird
langsam dünner. Erst nach einer Wartezeit, dann um einen kleinen Anteil pro Pflege-Durchgang.
„Benutzt“ heißt: post feuert und pre hat in den letzten ~5 Ticks gefeuert.
- **Einstellung:** `--decay` (1), `--decay_delay` (3000 Ticks), `--decay_rate` (0.002 pro Durchgang), `--decay_rate_in` (0 = wie `decay_rate`; eigene Rate nur für Eingangs-Synapsen, für Tests [R7]).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()`; „benutzt“ (`last_active`) in `src/learning.c`.

---

## 6. Schutz für vergessende Neuronen

### Disuse-Schutz (protect_src 2, protect_grace, protect_ramp)
Der heutige Standard: Ein Neuron gilt als „vergessend“, sobald seine gefestigten Leitungen
*nicht mehr benutzt* werden. Nach einer Wartezeit wächst der Schutz in einer Rampe auf das
volle Rekordgewicht – wie ein Arbeitsplatz, der für jemanden in Elternzeit freigehalten wird.
- **Einstellung:** `--protect_src` (2), `--protect_grace` (1000 Ticks), `--protect_ramp` (2000 Ticks).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()` (berechnet `forgot_w`).
- **Beleg:** Schützt A’s Schwellen ab ~2000 Ticks nach A’s Verschwinden statt nach ~5000 [R2]. Hält B aber nicht von A’s Neuronen fern, seit B wirklich gelernt wird [R3].

### protect_in_only (nur Eingangs-Leitungen zählen)
Normalerweise zählen zum Schutzgewicht eines Neurons auch seine *rekurrenten* Leitungen
(von anderen inneren Neuronen) und deren Spuren auf dem Dachboden. Mit diesem Schalter
zählen nur Eingangs-Leitungen – also nur das, was das Neuron über ein Muster gelernt hat.
- **Einstellung:** `--protect_in_only` (1 = nur Eingangs-Leitungen; Standard, seit [R8] gezeigt hat, dass rekurrente Leitungen nur die Zahl „geschützter“ Neuronen aufblähen; 0 = alle Leitungen zählen).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()` (`dorm_w_in`), `src/main.c` – `protection_weight()`.
- **Warum / Beleg:** Ohne rekurrente Leitungen stieg die Zahl ungeschützter Neuronen von ~80 auf ~189 [R7] – rekurrente Leitungen machen viele Neuronen „geschützt“, ohne dass sie ein Muster vergessen. Messung: [R8].

### Reservierte Neuronen
Älterer Name für Neuronen, die durch den Schutz für ihr altes Muster „reserviert“ werden.
Gleichbedeutend mit „vergessende Neuronen“.

### Schutzfaktor und protect_w
Der Schutz wirkt so: Das *Senken* der Schwelle wird durch 1 + Schutzgewicht / protect_w
geteilt. Ein Neuron mit viel vergessenem Gewicht senkt seine Schwelle also nur noch langsam
und ist für neue Muster schwerer zu gewinnen.
- **Einstellung:** `--protect_w` (0.5; 0 = Schutz aus; im Preset `main512` aus).
- **Wann er zählt:** Der Schutz wurde im 256er-Netz entwickelt, als es keine freien Neuronen gab. In `main512` (mit freien Neuronen und lernbarem B) hat er keine messbare Wirkung [R9]; er kann erst wieder wichtig werden, wenn die Kapazität erschöpft ist (Dauer-Lern-Test, [R10]).
- **Im Code:** `src/homeostasis.c` – `homeostasis_step()`; Auswahl des Schutzgewichts in `src/main.c` – `protection_weight()`.

### protect_floor (Schwellen-Untergrenze)
Zusätzlich zum langsameren Senken: Ein vergessendes Neuron darf seine Schwelle nie unter
protect_floor × die Schwelle senken, die es vorher hatte. Eine feste Grenze statt nur
„langsamer“. „Vergessend“ heißt hier: Schutzgewicht ≥ 10 % von protect_w.
- **Einstellung:** `--protect_floor` (0.9; 0 = aus).
- **Im Code:** `src/homeostasis.c` – `homeostasis_step()` (`thr_ref`).
- **Beleg:** Wirkt nur bei sehr schneller Homöostase (homeo_ratio 25: Trennung 0.66 → 0.73); bei 100 und langsamer greift sie nie [R2].

### protect_ltp (Schutz an den Leitungen)
Statt (oder zusätzlich zu) den Schwellen: Auch das *Stärker-Werden* von Eingangs-Leitungen auf
ein vergessendes Neuron wird durch denselben Faktor geteilt. Dann sollte ein neues Muster eher
freie Neuronen gewinnen.
- **Einstellung:** `--protect_ltp` (0 = aus).
- **Im Code:** `src/learning.c` – `ltp_factor()`.
- **Beleg:** Kleiner Gewinn (Trennung 0.27 → 0.38 bzw. 0.78 → 0.85), aber B wandert auf C’s und D’s Neuronen statt auf freie, und lernt 10–20 % langsamer [R4]. **Bleibt aus.** Bevor es je eingeschaltet wird, muss gemessen werden, ob C’s und D’s Trennschärfe darunter leiden.

### protect_src (0 / 1 / 2) und Schutzgewicht
Bestimmt, was als „vergessenes Gewicht“ (Schutzgewicht) eines Neurons zählt:
- **0:** nur das Gewicht seiner Spuren auf dem Dachboden. Beleg: kam zu spät, erst ~13 000 Ticks nach Beginn von Phase 2 [R1].
- **1:** „vergessenes gefestigtes Gewicht“ – wie weit seine gefestigten, unbenutzten Leitungen unter ihrem Rekord liegen, plus der Dachboden. Beleg: greift ab dem Verfall (~3000 Ticks), besser als 0 [R1].
- **2:** Disuse-Schutz (siehe oben), Standard. Beleg: [R2].
- **Einstellung:** `--protect_src` (2).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()` (`forgot_w`), `src/main.c` – `protection_weight()`.

### Vergessendes Neuron (forgetting neuron)
Ein Neuron, dessen Schutzgewicht mindestens 10 % von protect_w beträgt – es ist gerade dabei,
ein Muster zu vergessen. Kennzahl `from_prot`: wie viel von B’s Antwort von solchen Neuronen
kommt.
- **Im Code:** `src/homeostasis.c` (`forgetting`), `src/main.c` – `b_landing()`.
- **Beleg:** Im 256er-Netz kommen 84 % von B’s Spikes von vergessenden Neuronen – der Schutz verhindert das nicht [R3].

---

## 7. Experimente und Messgrößen

### A/B/A-Protokoll und Phasen
Das Hauptexperiment. Phase 1: A, C, D gemischt (A wird gelernt). Phase 2: B, C, D (A fehlt,
soll vergessen werden; endet mit dem Test). Phase 3: A, B, C, D (A kommt zurück – wie schnell
wird es wiedererkannt?). Je 80 / 80 / 100 Präsentationen.
- **Einstellung:** `--protocol` (0 = alle Muster gemischt; 1 = A/B/A), `--p1_presentations` (80), `--p2_presentations` (80), `--p3_presentations` (100).
- **Im Code:** `src/experiment.c` – `experiment_init()` (Ablauf), `experiment_print_aba()` (Auswertung); Messreihen mit `scripts/aba_run.sh`, `scripts/homeo_sweep.sh`.

### A/B-Zusammenstoß (A/B collision)
A und B landen auf denselben Neuronen und lassen sich danach kaum noch unterscheiden.
Gemessen mit area(all). Wichtig: Bis zur Korrektur [R3] wurde B gar nicht gelernt – die
früheren „Zusammenstoß“-Zahlen [R1], [R2] maßen A gegen B’s Rauschen. Seit B lernbar ist,
landet B zu ~90 % auf A’s altem Team, weil es keine freien Neuronen gibt; mit mehr Platz
(`main512`) nur noch zu ~60 %.
- **Beleg:** [R3] „Corrected interpretation“, [R4] „Capacity“, [R5].

### area(all) gegen area(C,D)
Mittlere Trennschärfe (Margin) von A über die ersten 10 Präsentationen nach der Rückkehr.
area(C,D) misst sie nur gegen die Ablenker C und D (Wiedererkennen), area(all) gegen alle
Muster einschließlich B (Zusammenstoß). Liegt area(all) weit unter area(C,D), stört B.
- **Im Code:** `src/experiment.c` – `criterion()` (`auc`); RESULT-Felder `auc_d`, `auc_a`; Spalten in `scripts/aba_agg.awk`.

### B-Lernmaß (t2, lrn2, own2, own2_a)
Wird B in Phase 2 genauso gut gelernt wie A in Phase 1? Gleiche Messlatte wie für A: Ticks
bis zum Kriterium (`t2` gegen `t1`), Lernfläche über die ersten 10 Präsentationen (`lrn2`
gegen `lrn1`), Trennschärfe am Phasenende (`own2` gegen `own1`) und B gegen A’s alten Code
(`own2_a`).
- **Im Code:** `src/experiment.c` – `experiment_print_aba()`, `mean_end_margin()`; `scripts/b_agg.awk`.
- **Beleg:** Deckte auf, dass B nie gelernt wurde [R3].

### Bedingungen pool / delete / none
Die drei Vergleichsvarianten des Vergessens: **pool** – vergessene Leitungen auf den Dachboden
(die Idee); **delete** – endgültig löschen (Vergleich); **none** – nichts entfernen, kaum
Vergessen (nur Referenz). In den Tabellen gibt es zusätzlich `delete_ps0`: Löschen mit dem
alten Schutz (`protect_src=0`), was beim Löschen „gar kein Schutz“ bedeutet.
- **Einstellung:** `--forget_mode` (2 / 1 / 0).
- **Im Code:** `src/dormant_pool.c` – `memory_maintenance()`; `scripts/homeo_sweep.sh`.

### cos_ref (Code-Erhalt)
Wird A nach der Rückkehr von *denselben* Neuronen beantwortet wie vor dem Vergessen?
Kosinus-Ähnlichkeit der Antwort mit A’s letzter Antwort vor Phase 2: 1 = genau dasselbe Team,
0 = ganz andere Neuronen.
- **Im Code:** `src/experiment.c` – `evaluate()` (`cos_ref`), `experiment_print_aba()` (`auc_ref`).
- **Beleg:** Pool ~0.9, Löschen ~0.6 [R3], [R5].

### Gewichts- und Kosinus-Vergessenstest (`aud_w1/aud_w0`, `cosp_a`, `cos_f`)
Zwei weitere Arten zu prüfen, ob A vergessen ist, ohne die Margin: **Gewicht** – A’s
Eingangsgewicht auf A’s Neuronen ist beim Test unter 40 % seines Werts am Anfang von Phase 2
gefallen; **Kosinus** – A’s Test-Antwort ähnelt A’s alter Antwort (`cosp_a`, das ist
cos_ref beim Test) nicht mehr als F’s Endantwort seiner eigenen Anfangsantwort (`cos_f`).
- **Im Code:** `src/main.c` (Gewichts-Buchhaltung), `src/experiment.c` – `experiment_print_aba()`, `evaluate_ctrl()`.
- **Warum / Beleg:** Mit IDF ist der Margin-Test als Vergessens-Maß ungeeignet [R7]; Messung: [R8].

### Kosinus-Ähnlichkeit (cosine)
Wie ähnlich zwei Antworten in ihrer *Form* sind (welche Neuronen wie oft feuern), unabhängig
von der Gesamtstärke: 1 = gleiche Form, 0 = keine gemeinsamen Neuronen. Grundlage von Margin
und cos_ref.
- **Im Code:** `src/experiment.c` – `cosine()`.

### Kriterium (criterion)
Wann gilt A als „sicher erkannt“? Wenn die Margin am Ende von 3 aufeinanderfolgenden
A-Präsentationen mindestens 80 % von A’s eigener Margin am Ende von Phase 1 erreicht
(„selbst-kalibrierend“). Zwei Versionen: gegen C, D und gegen alle Muster.
- **Einstellung:** `--crit_frac` (0.8), `--crit_run` (3), `--crit_check_ticks` (10).
- **Im Code:** `src/experiment.c` – `find_criterion()`, `criterion()`.

### Dauer-Lern-Test (continual learning, protocol 2)
Nach dem A/B/A-Protokoll lernt das Netz nacheinander neue Muster E, F, G, … – je eines pro
Phase. Wie ein Mensch, der nach und nach immer neue Namen lernen muss: Wann ist der Kopf
„voll“, und vergisst er dabei die alten? Jede Phase beginnt und endet mit dem nie gelernten
Kontrollmuster Z; am Ende werden alle älteren Muster (A, B, E, …) eingefroren getestet.
- **Einstellung:** `--protocol=2`, `--cl_new` (11 neue Muster), `--cl_cycles` (20 Runden je Phase), `--cl_schedule` (0 = nur das neue Muster + C, D; 1 = alle gelernten + das neue, als Vergleich: dann werden alte Muster wiederholt, und man sieht nur noch Verdrängung durch Platzmangel, nicht Vergessen durch Nichtgebrauch).
- **Messgrößen pro Phase:** freie Neuronen am Anfang (`n_free`), ob und wie schnell das neue Muster gelernt wird (`t_new`, `own_new`), wo es landet (`land_free`, `land_a`, `land_b`, `land_cd`, `land_new` = Neuronen früherer neuer Muster), Z’s Margin (`z`), und wie viele ältere Muster noch erkennbar sind (Margin über Z’s: `old_ok` von `old_n`, einzeln `m_A`, `m_B`, …).
- **Im Code:** `src/experiment.c` – `cl_build()`, `cl_assign()`, `cl_landing()`, `experiment_print_continual()`; Struktur `ClPhase` in `src/experiment.h`; `scripts/cl_run.sh`, `scripts/cl_agg.awk`.
- **Pool pro Phase (`CLP`-Zeilen):** Am Anfang jeder Phase wird der Pool „fotografiert“ (`ClPool`, gefüllt in `src/main.c` – `pool_snapshot()`). Pro Phase: Spuren am Ende (`pool`), in der Phase schlafen gelegt / verdrängt / gelöscht / zurückgeholt (`dormant`, `evicted`, `deleted`, `react`), Alter der ältesten Spur in Ticks (`oldest`) und die Spuren aus den *eigenen* Eingängen jedes zurückkehrenden Musters (`tr_A`, `tr_H`, …; gemeinsame Eingänge zählen nicht). So sieht man, ob alte Spuren viele neue Muster überleben. Im Code: `print_cl_pool()`.
- **Beleg:** [R10].

### Rückkehr-Phase (return phase, `cl_return`)
Nach dem letzten neuen Muster kommt eine Extra-Phase, in der ältere Muster wieder gezeigt
werden (gemischt mit C, D). Wie ein Wiedersehen mit Leuten, deren Namen man längst „vergessen“
hat: Fällt der Name schneller wieder ein als beim ersten Kennenlernen?
- **Einstellung:** `--cl_return` (leer = keine Rückkehr-Phase; z. B. `AHM`; erlaubt: A, B und die neuen Muster E …, höchstens 8; C, D sind ohnehin dabei).
- **Messgrößen (`RET`-Zeilen):** Ticks bis zum Kriterium beim ersten Lernen (`t_first`; A: Phase 1, neue Muster: ihre eigene Phase) und bei der Rückkehr (`t_ret`), die eingefrorene Test-Margin kurz vorher und Z’s Margin (`probe`, `z`: war das Muster wirklich vergessen?), die Margin der ersten Rückkehr-Präsentation (`m1`), und `cos1` / `cos10` = cos_ref der ersten / Mittel der ersten 10 Rückkehr-Präsentationen gegen die letzte trainierte Antwort vor dem Weglassen (1 = dieselben Neuronen wie früher).
- **Achtung:** Neue Muster lernt das trainierte Netz beim ersten Mal schon in ~1 Präsentation (~230 Ticks; weniger als ~210 geht beim ersten Lernen gar nicht, weil das Kriterium die vorige Antwort braucht). Für sie ist darum Pool gegen Löschen bei der Rückkehr der sinnvolle Vergleich, nicht „erstes Lernen gegen Rückkehr“.
- **Im Code:** `src/experiment.c` – `experiment_parse_return()`, `cl_build()` (Rückkehr-Teil), `evaluate()` (cos_ref gegen `ret_ref`), `print_cl_return()`; `scripts/cl_ret_agg.awk`.
- **Warum / Beleg:** Prüft die Ersparnis über viele dazwischen gelernte Muster hinweg. Mit Pool kommen A, H und M bei Überlappung 0 in ~20 Ticks und mit altem Code zurück (cos_ref ~0.95), mit Löschen in ~235 Ticks mit neuen Neuronen (~0.07) [R10].

### Ablenker (distractors C, D)
Die Muster C und D sind in allen drei Phasen dabei. So kann man jederzeit prüfen, ob das Netz
A (oder B) von anderen Mustern unterscheidet, und das Netz hat immer etwas zu tun.
- **Im Code:** `src/experiment.c` – `evaluate()` (`margin_dist`), `checkpoint()`.

### fad / fadN / rch (Tabellenspalten)
`fad` = in wie vielen Läufen A beim Test nach dem *alten* Maßstab vergessen war (Margin unter
80 % von A’s eigener Margin). `fadN` = dasselbe nach dem *neuen* Maßstab: A’s Margin ist nicht
höher als die des nie gelernten Musters F („-“, wenn es kein F gab). `rch` = in wie vielen
Läufen A in Phase 3 das Kriterium erreichte; `rch2` = dasselbe für B in Phase 2.
- **Im Code:** `scripts/aba_agg.awk`, `scripts/b_agg.awk`.
- **Warum / Beleg:** Ist A nicht vergessen, sind Ersparnis-Zahlen bedeutungslos (so bei `ltd_gate` [R3] und IDF [R4], [R5]). Der alte Maßstab war zu großzügig: Bei Überlappung 0.5 meldete er 8/8 vergessen, der neue 0/8 [R6].

### Nur-eigene-Eingänge-Test (probe_unique)
Zusätzlich zu F werden A und F noch einmal *ohne* ihre gemeinsamen Eingänge gezeigt (nur die
eigenen Eingänge), je am Anfang und Ende von Phase 2, eingefroren. So kann man A und F auf
einer Skala vergleichen, auf der die gemeinsamen Eingänge die Antwort nicht dominieren.
- **Einstellung:** `--probe_unique` (0 = aus; 4 weitere eingefrorene Präsentationen, nur mit F).
- **Im Code:** `src/experiment.c` – `evaluate_ctrl()` (Arten `CTRL_AU`, `CTRL_FU`), `make_patterns()`; RESULT-Felder `uniq_a`, `uniq_f`.
- **Warum / Beleg:** Prüft, ob IDF A nur auf einer anderen Skala misst oder A wirklich besser behält [R8].

### Neues Muster F / Z (novel probe)
Ein Muster, das das Netz **nie** lernt (in [R6]–[R8] „F“ genannt, seit dem Dauer-Lern-Test „Z“, weil F dort ein normales neues Muster ist). Es wird nur zweimal eingefroren gezeigt: am
Anfang von Phase 2 und direkt vor A’s Test. Seine Margin (Antwort am Ende gegen Antwort am
Anfang, minus Ähnlichkeit zu C und D) zeigt, wie „wiedererkannt“ ein Muster aussieht, das gar
nicht gelernt wurde – das ist die Messlatte für „vergessen“. Wie ein Vergleichsfoto eines
Fremden: Erkennt man A nicht besser als ihn, hat man A vergessen.
- **Einstellung:** `--novel_probe` (1). Braucht Platz für F’s eigene Eingänge, also eine Überlappung > 0 bei den Standardgrößen; sonst gibt es kein F und die Spalte zeigt „-“. Phase 2 wird um die 2 eingefrorenen Präsentationen verlängert, damit B, C und D gleich oft kommen.
- **Im Code:** `src/experiment.c` – `experiment_novel_fits()`, `experiment_ctrl_probes()`, `evaluate_ctrl()` (Art `CTRL_F`), `make_patterns()` (Zeile für F); RESULT-Felder `novel_d`, `novel_a`.
- **Warum / Beleg:** Der alte Vergessens-Test war verfälscht: Ein kaum gelerntes Muster erreicht schon ~0.4–0.5 [R5]. Mit F zeigte sich: Ohne IDF ist A nach 80 Präsentationen noch nicht vergessen, nach 160 schon; mit IDF auch nach 240 nicht [R6].

### Lernfläche (lrn1 / lrn2)
Mittlere Margin über die ersten 10 Präsentationen eines neuen Musters (A in Phase 1, B in
Phase 2). Größer = schneller gelernt.
- **Im Code:** `src/experiment.c` – `experiment_print_aba()`.

### Margin (Trennschärfe)
Wie viel ähnlicher die Antwort auf A ihrer eigenen letzten A-Antwort ist als der Antwort auf
das ähnlichste andere Muster: cos(A, A’s letzte Antwort) − max cos(A, anderes Muster).
Über 0 = A wird erkannt; nahe 1 = sehr deutlich. `margin_dist` vergleicht nur mit C, D.
- **Im Code:** `src/experiment.c` – `evaluate()`, `checkpoint()` (alle 10 Ticks innerhalb einer Präsentation).

### Ersparnis (savings)
Die Forschungsfrage in Zahlen: Ticks bis zum Kriterium beim ersten Lernen geteilt durch Ticks
beim Wiederlernen. 100 heißt: Wiederlernen ist 100-mal schneller. Gezählt in Schritten von
10 Ticks, daher springen große Werte stark (10 statt 20 Ticks halbiert die Zahl).
- **Im Code:** `src/experiment.c` – `experiment_print_aba()`; Spalten `sav(C,D)`, `sav(all)`.
- **Beleg:** Pool ~60–115, Löschen ~7–9 [R1]–[R5]. Nur gültig, wenn A vorher wirklich vergessen war (`fadN`, siehe „Neues Muster F“). Ohne IDF bei Überlappung 0.5 und doppelt langer Phase 2: Pool lernt A in 8/8 Läufen wieder, Löschen in 0/8 [R6].

### Muster-Überlappung (pattern_overlap)
Anteil der aktiven Eingänge eines Musters, den *alle* Muster gemeinsam haben. 0 = völlig
getrennte Muster; 0.5 = die Hälfte der Eingänge ist überall gleich, nur der Rest
unterscheidet die Muster.
- **Einstellung:** `--pattern_overlap` (0), `--pattern_density` (0.25 der Eingänge je Muster).
- **Im Code:** `src/experiment.c` – `make_patterns()`.
- **Beleg:** Bei 0.5 ist das Problem ein Kodierungsproblem, kein Schwellenproblem: auch ohne Homöostase schlecht getrennt; IDF (Modus 1) hilft deutlich [R2], [R4], [R5].

### Preset `main512` (Hauptkonfiguration)
Eine benannte Sammlung von Einstellungen: 512 innere Neuronen bei gleichem Budget k = 16,
automatische Zielrate (0.015), dazu passend skalierte Werte pro Neuron (`max_out` 320,
`p_recurrent` 0.025, `pool_capacity` 8192, `sprout_rate` 0.4). So bleiben freie Neuronen für
neue Muster übrig. Ausdrücklich angegebene Parameter überschreiben das Preset.
- **Einstellung:** `--preset=main512` (Standard: `default`). In `main512` ist der Schutz aus (`protect_w` 0, `protect_floor` 0), weil er dort keine messbare Wirkung hat [R9].
- **Im Code:** `src/config.c` – `PRESET_MAIN512`, `apply_preset()`.
- **Beleg:** [R4] „Capacity“, [R5].

### Ablations-Tabelle
Man schaltet in der Hauptkonfiguration jeweils *einen* Mechanismus ab und schaut, was sich
ändert – wie bei einem Auto, bei dem man nacheinander einzelne Teile ausbaut, um zu sehen,
wofür jedes gut ist. Zeilen: Budget, Homöostase, Pool, Schattenantrieb, Schutz aus; IDF an.
- **Im Code:** `scripts/ablation.sh` (Basis: `main512`, Phase 2 doppelt lang, Pool, kein IDF; Überlappung 0 und 0.5).
- **Beleg:** [R9]: Dachboden und Schattenantrieb sind entscheidend, das Budget ist nötig fürs Lernen, die Homöostase hält A und B getrennt, der Schutz hat in `main512` keine messbare Wirkung.

### Sweep (Messreihe)
Dasselbe Experiment für viele Einstellungen und je 8 Seeds, zusammengefasst als Tabelle mit
Mittelwert ± Standardabweichung.
- **Im Code:** `scripts/homeo_sweep.sh` (Homöostase-Tempo × pool/delete), `scripts/aba_run.sh` (ein Satz Seeds), `scripts/aba_agg.awk` und `scripts/b_agg.awk` (Tabellen).

### Test (probe)
Die letzte Präsentation von Phase 2 zeigt A, aber mit *eingefrorenem* Lernen (keine
Gewichtsänderung, keine Homöostase, kein Zurückholen). So sieht man, ob A wirklich vergessen
wurde, ohne es dabei neu zu lernen.
- **Einstellung:** `--probe` (1).
- **Im Code:** `src/experiment.c` – `experiment_is_probe()`; `src/main.c` (eingefrorener Tick, `print_probe()`).
- **Vorsicht:** Der Test vergleicht Antwort-*Formen*; ein kaum gelerntes Muster erreicht schon ~0.4–0.5, nahe am alten Ziel (~0.56) [R5]. Deshalb gibt es jetzt den Vergleich mit dem nie gelernten Muster F (`fadN`) [R6].

### Ticks bis zum Kriterium (ticks to criterion, t1 / t3)
Wie viele A-Ticks (nur Präsentationszeit von A, ohne Pausen und andere Muster) vergehen, bis
das Kriterium erreicht ist – in Phase 1 (`t1`) und Phase 3 (`t3`). −1 = nie erreicht.
- **Im Code:** `src/experiment.c` – `find_criterion()`.

### Weglassen (withhold)
Ein Zeitfenster, in dem A nicht gezeigt wird. Im A/B/A-Protokoll ist das genau Phase 2.
`react_whld` zählt, wie oft A’s Spuren in dieser Zeit fälschlich (durch Rauschen) zurückgeholt
wurden.
- **Einstellung:** `--withhold_from`, `--withhold_to` (0 = kein Fenster; bei `--protocol=1` automatisch).
- **Im Code:** `src/main.c` (Setzen aus den Phasen), `src/experiment.c` – `experiment_init()`.

### Gewichts-Buchhaltung (weight audit, `aud_*`)
Eine Diagnose wie ein Kontoauszug: Für A’s Eingangs-Leitungen auf A’s Original-Neuronen wird
in Phase 2 mitgeschrieben, *wodurch* sich ihr Gewicht ändert – Lernen nach oben (LTP), Lernen
nach unten (LTD, also Überschreiben durch andere Muster), Verfall, Skalierung, Anhebung durch
die Untergrenze, Reaktivierung, und was beim Verlassen (Dachboden/Beschneiden) noch übrig war.
- **Im Code:** `src/network.h` – `WeightAudit`, `audit_tracks()`; Einträge in `src/learning.c` (`post_triggered`), `src/dormant_pool.c` (`memory_maintenance`, `reactivate_entry`), `src/homeostasis.c`; Auswertung in `src/main.c`. RESULT-Felder `aud_w0` (Gewicht am Anfang), `aud_w1` (beim Test), `aud_ltp`, `aud_ltd`, `aud_decay`, `aud_scale`, `aud_floor`, `aud_removed`, `aud_react`.
- **Warum / Beleg:** Prüft die Vermutung, dass A mit IDF nur langsam über den Verfall verblasst [R7].

### Feuern von A’s Neuronen für B (`a_spikes_b`, `a_frac_b`)
Wie stark A’s Original-Neuronen in Phase 2 auf B antworten: Spikes pro B-Präsentation und
Anteil der A-Neuronen, die dabei überhaupt feuern. Feuern sie für B, werden ihre stillen
A-Eingänge durch die Lernregel geschwächt – das ist „Überschreiben“.
- **Im Code:** `src/main.c` (Hauptschleife, Phase 2).
- **Beleg:** [R7].

### Wo landet B (from_A, from_free, from_prot)
Anteil von B’s Spikes (letzte Präsentation in Phase 2), der von A’s Original-Team, von freien
Neuronen bzw. von vergessenden Neuronen kommt. Die Gruppen überlappen sich.
- **Im Code:** `src/main.c` – `b_landing()`; RESULT-Felder `b_from_a`, `b_from_free`, `b_from_prot`.
- **Beleg:** 256er-Netz: 90 % von A, 0 % frei [R3]; `main512`: ~60 % von A, 8 % frei [R4], [R5].
