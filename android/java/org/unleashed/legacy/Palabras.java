package org.unleashed.legacy;

import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/** Los textos de la instalacion, en los seis idiomas del juego. */
final class Palabras {
    private static final Map<String, String[]> TODAS = new HashMap<>();
    static {
        //  ingles, japones, frances, aleman, castellano, italiano
        TODAS.put("step_extract", new String[] {"Reading your disc", "ディスクを読み込んでいます", "Lecture de votre disque", "Deine Disc wird gelesen", "Leyendo tu disco", "Lettura del disco"});
        TODAS.put("step_check", new String[] {"Checking the game", "ゲームを確認しています", "Vérification du jeu", "Das Spiel wird geprüft", "Comprobando el juego", "Controllo del gioco"});
        TODAS.put("step_translate", new String[] {"Translating the game's code", "ゲームのコードを変換しています", "Traduction du code du jeu", "Der Spielcode wird übersetzt", "Traduciendo el código del juego", "Traduzione del codice del gioco"});
        TODAS.put("step_place", new String[] {"Putting everything in place", "ファイルを配置しています", "Mise en place des fichiers", "Dateien werden abgelegt", "Dejando todo en su lugar", "Sistemazione dei file"});
        TODAS.put("cancelled", new String[] {"The installation was cancelled.", "インストールをキャンセルしました。", "L'installation a été annulée.", "Die Installation wurde abgebrochen.", "La instalación se canceló.", "L'installazione è stata annullata."});
        TODAS.put("bad_file", new String[] {"This isn't a readable Wii disc image", "読み込める Wii ディスクイメージではありません", "Ce n'est pas une image disque Wii lisible", "Das ist kein lesbares Wii-Abbild", "No es una imagen de disco de Wii legible", "Non è un'immagine disco Wii leggibile"});
        TODAS.put("bad_game", new String[] {"This is another game", "別のゲームです", "C'est un autre jeu", "Das ist ein anderes Spiel", "Es otro juego", "È un altro gioco"});
        TODAS.put("bad_region", new String[] {"Another region: the USA version is needed", "別の地域版です。北米版が必要です", "Autre région : version américaine requise", "Andere Region: US-Version nötig", "Es de otra región: hace falta la de USA", "Altra regione: serve la versione USA"});
        TODAS.put("bad_revision", new String[] {"Another revision: revision 0 is needed", "別のリビジョンです。リビジョン 0 が必要です", "Autre révision : révision 0 requise", "Andere Revision: Revision 0 nötig", "Es otra revisión: hace falta la revisión 0", "Altra revisione: serve la revisione 0"});
        TODAS.put("bad_contents", new String[] {"The disc's files are changed or damaged. An unmodified copy is needed.", "ディスクの内容が変更または破損しています。未改変のコピーが必要です。", "Les fichiers du disque sont modifiés ou abîmés. Il faut une copie intacte.", "Die Dateien der Disc sind verändert oder beschädigt. Eine unveränderte Kopie ist nötig.", "Los archivos del disco están modificados o dañados. Hace falta una copia sin cambios.", "I file del disco sono modificati o danneggiati. Serve una copia intatta."});
        TODAS.put("no_space", new String[] {"There isn't enough free space", "空き容量が足りません", "Espace libre insuffisant", "Nicht genug freier Speicher", "No hay espacio libre suficiente", "Spazio libero insufficiente"});
        TODAS.put("tool_failed", new String[] {"One of the steps failed. The log says why.", "途中で失敗しました。詳しくはログをご覧ください。", "Une étape a échoué. Le journal dit pourquoi.", "Ein Schritt ist fehlgeschlagen. Das Protokoll nennt den Grund.", "Falló uno de los pasos. El registro dice por qué.", "Uno dei passaggi non è riuscito. Il registro spiega il motivo."});
        TODAS.put("step_compile", new String[] {"Building the game for this device", "この端末用にビルドしています", "Compilation pour cet appareil", "Das Spiel wird für dieses Gerät gebaut", "Compilando el juego para este celular", "Compilazione per questo dispositivo"});
        TODAS.put("step_wait", new String[] {"This takes several minutes, only the first time. The device may get warm.", "初回のみ、数分かかります。端末が熱くなることがあります。", "Cela prend plusieurs minutes, seulement la première fois. L'appareil peut chauffer.", "Das dauert mehrere Minuten, nur beim ersten Mal. Das Gerät kann warm werden.", "Tarda varios minutos, solo la primera vez. El celular puede calentarse.", "Richiede diversi minuti, solo la prima volta. Il dispositivo può scaldarsi."});
        TODAS.put("welcome", new String[] {"Choose your Sonic Unleashed disc image for Wii (USA version): ISO, RVZ or WBFS.\nIt's the only thing needed. About 4.4 GB of free space.", "Wii版「Sonic Unleashed」（北米版）のディスクイメージを選んでください：ISO、RVZ、WBFS。\n必要なのはこれだけです。空き容量は約4.4 GB必要です。", "Choisissez votre image disque de Sonic Unleashed pour Wii (version américaine) : ISO, RVZ ou WBFS.\nC'est tout ce qu'il faut. Environ 4,4 Go d'espace libre.", "Wähle dein Abbild von Sonic Unleashed für Wii (US-Version): ISO, RVZ oder WBFS.\nMehr ist nicht nötig. Etwa 4,4 GB freier Speicher.", "Elige tu imagen de disco de Sonic Unleashed de Wii (versión de USA): ISO, RVZ o WBFS.\nEs lo único que hace falta. Necesita unos 4,4 GB libres.", "Scegli la tua immagine disco di Sonic Unleashed per Wii (versione USA): ISO, RVZ o WBFS.\nNon serve altro. Circa 4,4 GB di spazio libero."});
        TODAS.put("choose", new String[] {"Choose the disc image", "ディスクイメージを選ぶ", "Choisir l'image disque", "Abbild wählen", "Elegir la ISO", "Scegli l'immagine"});
        TODAS.put("again", new String[] {"Your game's files are already here. What's left is building the game.", "ゲームのファイルは保存済みです。あとはビルドするだけです。", "Les fichiers du jeu sont déjà là. Il reste à compiler le jeu.", "Die Spieldateien sind schon da. Das Spiel muss nur noch gebaut werden.", "Los archivos de tu juego ya están. Falta armar el juego.", "I file del gioco ci sono già. Resta da compilare il gioco."});
        TODAS.put("go_on", new String[] {"Continue", "続ける", "Continuer", "Weiter", "Continuar", "Continua"});
        TODAS.put("play", new String[] {"Play", "プレイ", "Jouer", "Spielen", "Jugar", "Gioca"});
        TODAS.put("report", new String[] {"Error report", "エラーレポート", "Rapport d'erreur", "Fehlerbericht", "Informe de errores", "Segnalazione errori"});
        TODAS.put("crashed", new String[] {"The game closed by itself last time", "前回、ゲームが突然終了しました", "Le jeu s'est fermé tout seul la dernière fois", "Das Spiel hat sich beim letzten Mal von selbst beendet", "La última vez el juego se cerró solo", "L'ultima volta il gioco si è chiuso da solo"});
        TODAS.put("report_about", new String[] {"The report holds the game's logs, your device's model and the options. No saves. Nothing is sent unless you send it.\nFor a graphics problem, add a screenshot and say where it happens.", "ゲームのログ、端末の機種、設定が入ります。セーブデータは含まれません。自分で送らない限り送信されません。\n画面の不具合は、スクリーンショットと発生場所も添えてください。", "Le rapport contient les journaux du jeu, le modèle de l'appareil et les options. Aucune sauvegarde. Rien n'est envoyé sans vous.\nPour un problème graphique, ajoutez une capture et dites où il se produit.", "Der Bericht enthält die Protokolle des Spiels, das Gerätemodell und die Optionen. Keine Spielstände. Nichts wird ohne dich gesendet.\nBei Grafikfehlern füge ein Bildschirmfoto hinzu und schreibe, wo es passiert.", "El informe lleva los registros del juego, el modelo del celular y las opciones. No lleva partidas. No se envía nada si no lo mandas tú.\nSi es un error gráfico, agrega una captura y cuenta dónde pasa.", "Contiene i registri del gioco, il modello del dispositivo e le opzioni. Nessun salvataggio. Nulla viene inviato senza di te.\nPer un problema grafico, aggiungi uno screenshot e di' dove succede."});
        TODAS.put("report_making", new String[] {"Gathering the logs…", "ログを集めています…", "Collecte des journaux…", "Protokolle werden gesammelt…", "Juntando los registros…", "Raccolta dei registri…"});
        TODAS.put("report_saved", new String[] {"Saved on your device:", "端末に保存しました：", "Enregistré sur l'appareil :", "Auf dem Gerät gespeichert:", "Guardado en tu celular:", "Salvato sul dispositivo:"});
        TODAS.put("report_failed", new String[] {"The report couldn't be saved.", "レポートを保存できませんでした。", "Le rapport n'a pas pu être enregistré.", "Der Bericht konnte nicht gespeichert werden.", "No se pudo guardar el informe.", "Impossibile salvare la segnalazione."});
        TODAS.put("report_send", new String[] {"Share the report", "レポートを共有", "Partager le rapport", "Bericht teilen", "Compartir el informe", "Condividi la segnalazione"});
        TODAS.put("report_page", new String[] {"Open the issues page (GitHub)", "不具合報告ページを開く（GitHub）", "Ouvrir la page des problèmes (GitHub)", "Fehlerseite öffnen (GitHub)", "Abrir la página de errores (GitHub)", "Apri la pagina dei problemi (GitHub)"});
        TODAS.put("report_back", new String[] {"Back", "戻る", "Retour", "Zurück", "Volver", "Indietro"});
        TODAS.put("done", new String[] {"All done! From now on the game starts straight away.\nThe disc image is no longer needed.", "完了しました！次回からすぐにゲームが始まります。\nディスクイメージはもう必要ありません。", "Terminé ! Désormais, le jeu démarre directement.\nL'image disque n'est plus nécessaire.", "Fertig! Ab jetzt startet das Spiel direkt.\nDas Abbild wird nicht mehr gebraucht.", "¡Listo! De ahora en más el juego empieza directamente.\nLa ISO ya no hace falta.", "Fatto! D'ora in poi il gioco parte subito.\nL'immagine del disco non serve più."});
    }
    static String di(String clave) {
        String[] t = TODAS.get(clave);
        if (t == null) return clave;
        switch (Locale.getDefault().getLanguage()) {
            case "ja": return t[1];
            case "fr": return t[2];
            case "de": return t[3];
            case "es": return t[4];
            case "it": return t[5];
            default: return t[0];
        }
    }
}
