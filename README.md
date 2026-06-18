# Plot2D — NumWorks N0110

App per calcolatrice **NumWorks N0110** con firmware [Upsilon](https://getupsilon.web.app/) che plotta funzioni di due variabili `f(x,y)` come curve di livello (isolinee).

![icon](icon.png)

## Funzionalità

- **Heatmap** colorata: blu→ciano→verde→giallo→rosso in base al valore di f
- **Isolinee** (marching squares, 20 livelli) con range di colore stabile durante il pan
- **Punti stazionari**: curva **∂f/∂x = 0** in magenta + curva **∂f/∂y = 0** in arancio — si incrociano dove ∇f = 0
- **Assi** x=0 e y=0 se nel dominio
- **Editor funzione** on-device: tasti sin/cos/tan/ln/log/sqrt/xʸ/π/x, alpha+lettere per y e altri nomi
- **Parser** ricorsivo discendente con precedenza corretta (es. −2² = −4)

## Comandi

| Tasto | Azione |
|-------|--------|
| Frecce | Pan (10% per passo) |
| + / − | Zoom in / out |
| EXE | Modifica la funzione |
| OK | Mostra/nascondi heatmap |
| Toolbox | Ricalibrare il range f sul visibile corrente |
| Back/Home | Esci |

## Sintassi delle funzioni

Operatori: `+ - * / ^`  
Funzioni: `sin cos tan exp ln log sqrt abs`  
Costanti: `pi` `e`  
Variabili: `x` `y`

Esempi:
```
sin(x)*cos(y)
x^2/2 - y^3/3
sqrt(x^2 + y^2)
exp(-(x^2+y^2))
```

## Come installare (firmware Upsilon)

1. Avvia il server locale dall'installer Upsilon-External:
   ```
   git clone https://github.com/UpsilonNumworks/Upsilon-External
   cd Upsilon-External
   cp -r /path/to/plot2d-numworks apps/Plot2D
   # registra l'app in apps/apps.js aggiungendo in cima:
   # { name: "Plot2D", description: {en: "Level curves of f(x,y)"} },
   python3 -m http.server 8000
   ```
2. Apri **Chromium** su `http://localhost:8000`
3. Seleziona Plot2D (+ le altre app che vuoi mantenere) e flasha
4. Se la calcolatrice supera i 2 MB: tieni **6 + RESET** → STM32 BOOTLOADER

## Come compilare

Richiede `arm-none-eabi-gcc`:

```bash
make          # produce app.elf
make test     # test del parser (richiede gcc host)
```

## Struttura

```
main.c          — rendering (heatmap, marching squares, editor, event loop)
parser.c/h      — parser ricorsivo discendente → AST → eval
parser_test.c   — test suite host (gcc)
api/            — API Upsilon-External (MIT, da UpsilonNumworks/Upsilon-External)
icon.png        — icona 55×56
app.icon        — icona in formato LZ4/RGB565 per l'installer
app.elf         — binario precompilato
```

## Licenza

MIT
