# Singles 2: Triple Trouble Revived

*[Read in English](README.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![Josh e Anna nell'appartamento, su un monitor ultralargo](docs/screenshot.jpg)

**Singles 2: Triple Trouble** (Rotobee, Deep Silver, 2005; in Italia "Singles 2: Cuori in affitto"), la simulazione di
vita su tre persone che dividono un appartamento, ora funziona su Windows 10 e 11 da una cartella, alla risoluzione del
monitor, anche ultralargo e 4K. Testi in italiano, inglese, francese, tedesco, spagnolo e ungherese; filmati e narratore
in italiano o in inglese. È un gioco per adulti.

Il programma originale resta invariato: questo progetto gli dà una `d3d9.dll`, che Windows carica dalla cartella del
gioco, e un piccolo programma d'avvio per scegliere la lingua.

## Giocare

1. Scarica `Singles2-TripleTrouble-Revived.zip` dalla pagina [Releases](../../releases) ed estrailo.
2. Avvia `Singles2TripleTrouble.exe`, scegli lingua e schermo e premi *Gioca*.

Nessuna installazione, nessun disco, nessun diritto di amministratore. Salvataggi, foto, impostazioni e log restano nella
cartella del gioco.

| Azione | Tasti |
| --- | --- |
| Sposta la visuale | W, A, S, D |
| Ruota la visuale | Q, E |
| Salta un filmato, apri il menu | Esc |

## Cosa sistema

- **Qualsiasi risoluzione.** L'immagine ha la misura e la forma del monitor, senza cambiare la risoluzione di Windows. Su
  uno schermo largo tutto era stirato di lato: ora persone e stanze mantengono le proporzioni e si vede di più ai lati.
- **Filmati.** Mantengono la loro forma, con le bande nere, invece di riempire uno schermo largo o cambiarne la modalità.
- **Velocità.** Con una scheda nVidia il gioco muoveva i personaggi con il processore, un rimedio per le schede del 2005.
  Ora lo fa la scheda grafica.
- **Immagine.** Antialiasing e filtro anisotropico, e le foto scattate nel gioco funzionano anche così. Personaggi e
  ombre migliori sono scelti dal primo avvio.
- **Avviso falso.** Le opzioni segnalavano poca memoria video su schede che ne hanno molta.
- **Lingue.** Sei lingue da scegliere a ogni avvio.

## Impostazioni

`Singles2Revived.ini`, accanto al gioco (aprilo con il Blocco note):

| Sezione | Chiave | Valori (predefinito per primo) | Effetto |
| --- | --- | --- | --- |
| `[game]` | `language` | `auto`, `Italian`, `English`, `French`, `German`, `Spanish`, `Hungarian` | la scrive il programma d'avvio; auto = lingua di Windows |
| `[launcher]` | `ask` | `1`, `0` | 0 avvia subito il gioco (tieni premuto Maiusc per scegliere di nuovo) |
| `[display]` | `mode` | `borderless`, `window` | tutto il monitor, o una finestra |
| `[display]` | `width`, `height` | `0`, una misura | solo finestra; 0 = gran parte dello schermo |
| `[display]` | `vsync` | `1`, `0` | aspetta lo schermo |
| `[display]` | `max_fps` | `0`, un numero | limite di immagini al secondo (0 = nessuno) |
| `[display]` | `anisotropy` | `16` ... `1` | pavimenti e pareti più nitidi in lontananza (1 = spento) |
| `[display]` | `antialiasing` | `4`, `0`, `2`, `8` | bordi più morbidi |
| `[port]` | `log` | `1`, `0`, `2` | `Singles2Revived.log`: normale, spento, dettagliato |

## Compilare

Servono Python 3 con `pefile` e `Pillow` (`capstone` solo per gli strumenti di analisi), 7-Zip e Visual Studio 2022 con
C++. Il gioco non è in questo repository. `tools\build.py` legge:

- un'immagine del DVD italiano (quella usata qui è di 5.291.999.232 byte, SHA-256
  `8ed86472bb6be797c474696b9f5580477f71e176df9d24125a3914a871b7b17e`);
- il programma del gioco, versione 1.4 (MD5 `d65a963ae9000fb0c1ec987b646de862`), l'unica che il port conosce;
- `d3dx9_28.dll` a 32 bit, dai DirectX End-User Runtimes di Microsoft (giugno 2010).

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 -Iso "percorso\del\disco.iso" -Exe "percorso\di\Singles2.exe"
```

Scrive `dist\Singles 2 - Triple Trouble\` e `dist\Singles2-TripleTrouble-Revived.zip`. Per lo sviluppo,
`python -I tools\build.py` crea `game\` e `build.bat` ci mette la DLL e il programma d'avvio.

Il contenuto delle cartelle e i test automatici sono descritti nel [README inglese](README.md); come funzionano il
gioco e il port è in `NOTES.md` (in inglese).

## Licenza

Il codice di questo repository è sotto [licenza MIT](LICENSE). Singles 2: Triple Trouble e i suoi dati appartengono ai
rispettivi titolari dei diritti.

## Supporto

Questo progetto è gratuito. Se ti è utile, puoi [offrirmi un caffè su Ko-fi](https://ko-fi.com/xsauroxplayer).
