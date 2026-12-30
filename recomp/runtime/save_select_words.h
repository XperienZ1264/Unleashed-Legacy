// The words of the port's file select (save_select.c), in the order of WORDS_JAPANESE and on
// (options_words.h).
#pragma once

typedef enum {
  SELECT_DATA, SELECT_NAME, SELECT_EMPTY, SELECT_NO_PICTURE, SELECT_LIVES, SELECT_SUNS, SELECT_MOONS, SELECT_MODE, SELECT_MODERN, SELECT_ORIGINAL, SELECT_CHANGE, SELECT_ONCE,
  SELECT_PROGRESS, SELECT_STORY, SELECT_RANKS, SELECT_ITEMS, ABOUT_MODERN, ABOUT_ORIGINAL,
  ASK_PLAY, ASK_CREATE, ASK_ERASE, ASK_COPY, ASK_WHERE, ASK_COPY_HERE, ASK_COPY_OVER, ASK_ICON, ASK_USE_ICON,
  DO_START, DO_ERASE, DO_COPY, DO_LEAVE, DO_OK, SELECT_WORDS
} SelectWord;

static const char *const select_words[SELECT_WORDS][6] = {
  [SELECT_DATA] = {"データ", "FILE", "FICHIER", "DATEI", "FILE", "DATOS"},
  [SELECT_NAME] = {"ゲームデータ%d", "Game Data %d", "Partie %d", "Spielstand %d", "Dati di gioco %d", "Datos de juego %d"},
  [SELECT_EMPTY] = {"ゲームデータなし", "No Game Data", "Aucune partie", "Kein Spielstand", "Nessun dato di gioco", "No hay datos de juego"},
  [SELECT_NO_PICTURE] = {"NO IMAGE", "NO IMAGE", "PAS D'IMAGE", "KEIN BILD", "NO IMMAGINE", "NO HAY IMAGEN"},
  [SELECT_LIVES] = {"残機", "LIVES", "VIES", "LEBEN", "VITE", "VIDAS"},
  [SELECT_SUNS] = {"太陽のメダル", "SUN MEDALS", "MÉDAILLES SOLEIL", "SONNENMEDAILLEN", "MEDAGLIE SOLE", "MEDALLAS SOLARES"},
  [SELECT_MOONS] = {"月のメダル", "MOON MEDALS", "MÉDAILLES LUNE", "MONDMEDAILLEN", "MEDAGLIE LUNA", "MEDALLAS LUNARES"},
  [SELECT_MODE] = {"プレイモード", "PLAY MODE", "MODE DE JEU", "SPIELMODUS", "MODALITÀ", "MODO DE JUEGO"},
  [SELECT_MODERN] = {"モダン", "MODERN", "MODERNE", "MODERN", "MODERNO", "MODERNO"},
  [SELECT_ORIGINAL] = {"オリジナル", "ORIGINAL", "ORIGINAL", "ORIGINAL", "ORIGINALE", "ORIGINAL"},
  [SELECT_CHANGE] = {"切り替え", "Change", "Changer", "Ändern", "Cambia", "Cambiar"},
  [SELECT_ONCE] = {"あとから変えられるのは100%達成後だけです", "It can only be changed later with 100% of the game", "Modifiable plus tard seulement avec 100 % du jeu", "Später erst mit 100 % des Spiels änderbar", "Si potrà cambiare solo con il 100% del gioco", "Después solo se puede cambiar con el 100% del juego"},
  [SELECT_PROGRESS] = {"進行度", "PROGRESS", "PROGRESSION", "FORTSCHRITT", "PROGRESSO", "PROGRESO"},
  [SELECT_STORY] = {"ストーリー", "STORY", "HISTOIRE", "STORY", "STORIA", "HISTORIA"},
  [SELECT_RANKS] = {"Sランク", "S RANKS", "RANGS S", "S-RÄNGE", "GRADI S", "NOTAS S"},
  [SELECT_ITEMS] = {"コレクション", "COLLECTION", "COLLECTION", "SAMMLUNG", "COLLEZIONE", "COLECCIÓN"},
  [ABOUT_MODERN] = {"なめらかに減るブーストゲージ\nXbox 360版のボタン配置\nドリフトと下段キック\nウェアホッグは右トリガーでダッシュ", "A boost gauge that drains smoothly\nThe Xbox 360's buttons\nDrifting and the low kick\nThe Werehog dashes with a trigger", "Jauge de boost continue\nBoutons de la Xbox 360\nDérapage et coup de pied bas\nLe Werehog court avec la gâchette", "Stufenlose Boost-Leiste\nTasten der Xbox 360\nDriften und tiefer Tritt\nWerehog sprintet mit Schultertaste", "Barra del turbo continua\nTasti della Xbox 360\nDerapata e calcio basso\nIl Werehog corre con il grilletto", "Turbo con barra continua\nBotones de Xbox 360\nDerrape y patada baja\nEl Werehog corre con el gatillo"},
  [ABOUT_ORIGINAL] = {"Wii版のブースト\nWii版の操作\nレベルアップあり\nWii版のウェアホッグ", "The Wii's boost\nThe Wii's controls\nSonic levels up\nThe Wii's Werehog", "Le boost de la Wii\nLes commandes de la Wii\nSonic gagne des niveaux\nLe Werehog de la Wii", "Boost der Wii\nSteuerung der Wii\nSonic steigt im Level auf\nDer Werehog der Wii", "Il turbo della Wii\nI comandi della Wii\nSonic sale di livello\nIl Werehog della Wii", "El turbo de Wii\nLos controles de Wii\nSonic sube de nivel\nEl Werehog de Wii"},
  [ASK_PLAY] = {"このデータでプレイしますか？", "Play with this game data?", "Jouer avec cette partie ?", "Mit diesem Spielstand spielen?", "Giocare con questi dati?", "¿Jugar con estos datos de juego?"},
  [ASK_CREATE] = {"ここにゲームデータを作りますか？", "Create game data in this file?", "Créer une partie dans ce fichier ?", "In dieser Datei einen Spielstand anlegen?", "Creare i dati di gioco in questo file?", "¿Crear datos de juego en este archivo?"},
  [ASK_ERASE] = {"本当に消しますか？", "Are you sure you want to delete it?", "Voulez-vous vraiment l'effacer ?", "Wirklich löschen?", "Vuoi davvero eliminarli?", "¿Estás seguro de que quieres borrarlos?"},
  [ASK_COPY] = {"ゲームデータをコピーしますか？", "Copy this game data?", "Copier cette partie ?", "Diesen Spielstand kopieren?", "Copiare i dati di gioco?", "¿Copiar los datos de juego?"},
  [ASK_WHERE] = {"コピー先を選んでください", "Choose the file to copy it to", "Choisissez où la copier", "Wohin soll kopiert werden?", "Scegli dove copiarli", "Elige en qué archivo copiarlos"},
  [ASK_COPY_HERE] = {"ここにコピーしますか？", "Copy to this file?", "Copier dans ce fichier ?", "In diese Datei kopieren?", "Copiare in questo file?", "¿Copiar en este archivo?"},
  [ASK_COPY_OVER] = {"上書きしますか？", "Overwrite the data in this file?", "Remplacer la partie de ce fichier ?", "Spielstand in dieser Datei überschreiben?", "Sovrascrivere i dati di questo file?", "¿Reemplazar los datos de este archivo?"},
  [ASK_ICON] = {"アイコンを選んでください", "Select an icon.", "Choisissez une icône.", "Wähle ein Symbol.", "Seleziona un'icona.", "Selecciona un icono."},
  [ASK_USE_ICON] = {"このアイコンを使いますか？", "Use this icon?", "Utiliser cette icône ?", "Dieses Symbol verwenden?", "Usare questa icona?", "¿Usar este icono?"},
  [DO_START] = {"ゲーム開始", "START GAME", "JOUER", "SPIEL STARTEN", "INIZIA PARTITA", "EMPEZAR PARTIDA"},
  [DO_ERASE] = {"消す", "DELETE", "EFFACER", "LÖSCHEN", "ELIMINA", "BORRAR"},
  [DO_COPY] = {"コピー", "COPY", "COPIER", "KOPIEREN", "COPIA", "COPIAR"},
  [DO_LEAVE] = {"戻る", "BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"},
  [DO_OK] = {"OK", "OK", "OK", "OK", "OK", "OK"},
};
