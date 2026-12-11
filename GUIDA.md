# FM1-LA: dal sorgente alla tua FM-1

Il file da installare (`fm1la.fwsc`) si compila con il toolchain JieLi, e questo lo scarica da sé solo GitHub. La GitHub Action del progetto lo fa da sola e gratis.

## 1. Fare il pacchetto con GitHub

1. Crea un account su github.com, se non ce l'hai.
2. Crea un repository nuovo (pubblico, va bene come "fm1-la") e caricaci tutto il contenuto di questa cartella. Puoi farlo da terminale:
   ```
   cd fm1-la
   git init && git add . && git commit -m "FM1-LA"
   git branch -M main
   git remote add origin https://github.com/TUONOME/fm1-la.git
   git push -u origin main
   ```
   Se preferisci il sito: "Add file → Upload files". Ricordati della cartella nascosta `.github`, perché senza quella la build non parte.
3. Apri la scheda **Actions** del repository. La build "build" parte da sola, impiega circa 5-10 minuti e fa girare tutti i test.
4. Quando compare la spunta verde, apri la build. In fondo alla pagina, sotto **Artifacts**, scarica lo zip `fm1la-…`: al suo interno trovi `fm1la.fwsc`.

Se la build si ferma con una X rossa, mandami il log dello step che non è andato e lo sistemiamo.

## 2. Prima di installare

- Scarica e tieni da parte il firmware originale M-VAVE (V16, "PC Firmware" su m-vave.com/download).
- Ricorda la via d'uscita: se tieni premuti **OCT- e OCT+ per 5 secondi** entri in modalità update, e da lì puoi rimettere qualsiasi firmware, anche quello originale. Se il firmware si blocca due volte all'avvio, la FM-1 si riavvia in SAFE MODE con l'USB attivo.
- FM1-LA non è ancora stato provato su una FM-1 vera. Si appoggia sulla parte hardware di FM1-GM, che sulla FM-1 funziona, ma il primo a provarlo sarai tu.

## 3. Installare

- **Dal browser** (Chrome o Edge): apri `web/index.html` tramite un piccolo server (`cd web && python3 -m http.server`, poi vai su http://localhost:8000). Nella sezione installer scegli `fm1la.fwsc` con "Another package", collega la FM-1 via USB e premi Install.
- **Da terminale**: `python3 tools/fm1_install.py fm1la.fwsc` (con `--info` vedi la FM-1 senza scrivere niente).

## 4. Usarlo

Comandi e schermate sono quelli di FM1-GM: 16 tracce, sequencer e brani. Su ogni traccia, al posto di un suono GM, scegli una delle 128 patch LA (16 famiglie da 8, elencate nel README). Il canale 10 è la batteria. Il CC91 regola la mandata del riverbero e il CC93 quella del chorus; la mod wheel e l'aftertouch aggiungono vibrato.
