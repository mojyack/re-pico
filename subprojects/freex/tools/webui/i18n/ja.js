// Japanese UI texts (the only file with Japanese; keys are the English texts in app.js).
'use strict';

const I18N_JA = {
  // top bar, connection
  'Automatic': '自動', 'Light': 'ライト', 'Dark': 'ダーク',
  'Disconnect': '切断', 'Battery': '電池',
  'Set up the device': 'デバイスを設定',
  'Plug the Free2 / Free3 into this computer with a USB cable, then choose it in the list.':
    'USB ケーブルで Free2 / Free3 をつなぎ、一覧から選んでください。',
  'Connect': '接続', 'Connecting…': '接続中…',
  'Could not open the port.': 'ポートを開けませんでした。',
  'The device did not answer.': '機器が応答しませんでした。',
  'This browser cannot talk to USB serial devices (Web Serial).': 'このブラウザーは USB シリアル機器 (Web Serial) を扱えません。',
  'To change the keyboard directly, open this page in Google Chrome or Microsoft Edge (Linux, Windows or macOS).':
    'キーボードを直接設定するには、Google Chrome か Microsoft Edge (Linux / Windows / macOS) でこのページを開いてください。',
  'This browser did not give access to USB serial ports.': 'このブラウザーは USB シリアルポートを使わせてくれませんでした。',
  'Use Google Chrome or Microsoft Edge, or edit a settings file below.': 'Google Chrome か Microsoft Edge を使うか、下で設定ファイルを編集してください。',
  'Connected. The settings being edited are kept; write them to use them.': '接続しました。編集中の設定はそのままです。使うには本体に書き込んでください。',

  // file editing without a device
  'Edit a settings file': '設定ファイルを編集',
  'Open a file…': 'ファイルを開く…', 'Start from the default settings': '既定の設定から始める',
  'Opened "{f}".': '「{f}」を開きました。', 'New settings': '新しい設定',
  'Model shown (the Free2 has no third key)': '表示する機種 (Free2 には 3 つ目のキーがありません)',
  'Close': '閉じる', 'Close without saving the changes?': '変更を保存せずに閉じますか?',
  'Open…': '開く…', 'Save file': 'ファイルに保存', 'Connect…': '接続…',
  'Connect a keyboard and keep these settings, to write them to it.': 'キーボードを接続します。この設定はそのまま残るので、書き込めます。',
  'Start over from default…': '既定の設定に戻す…', 'Start over from default?': '既定の設定に戻しますか?',
  'All profiles in the editor become the built-in settings: keys a, b, c, no lights. The file is not changed until you save it.':
    '編集中の全プロファイルを組み込みの設定 (キー a, b, c、光なし) にします。保存するまでファイルは変わりません。',
  '1 change not saved to a file': '未保存の変更 1 件', '{n} changes not saved to a file': '未保存の変更 {n} 件',
  'No unsaved changes': '未保存の変更はありません',
  'On Linux your user needs access to serial devices. Run this once, then log out and in again:':
    'Linux では、ユーザーにシリアル機器を使う権限が必要です。次を一度実行し、ログインし直してください:',
  'Or install the udev rule from the README (tools/webui/README.md).': 'または README (tools/webui/README.md) の udev ルールを入れてください。',
  'Another program (or another tab) may be using the port.': '別のプログラム (または別のタブ) がポートを使っているかもしれません。',
  'Is it the freex firmware? Unplug the cable, plug it in again and retry.':
    'freex のファームウェアですか? ケーブルを抜き差ししてからやり直してください。',
  'Reconnected. Your changes are kept and not written yet.': '再接続しました。変更は残っています (まだ書き込んでいません)。',
  'The device was disconnected. Connect it again to write; your changes are kept.':
    '機器が切断されました。変更は残っています。書き込むにはもう一度接続してください。',

  // left column
  'Profile {n}': 'プロファイル {n}',
  'In use on the device': '本体で使用中', 'in use on the device': '本体で使用中',
  'Use on device': '本体で使う',
  'Switch the device to this profile now (for the current host).': '本体をすぐこのプロファイルに切り替えます (今の接続先で)。',
  'Select a key to change it. Hold it to see its light when pressed.': 'キーを選ぶと設定を変えられます。押したままにすると押したときの光が見えます。',
  'Body colour': '本体の色', 'Which colour is your {m}?': 'お使いの {m} は何色ですか?',
  'Saved on the device, for this picture.': 'この絵のために本体に保存します。',
  'Could not save the body colour: {e}': '本体の色を保存できませんでした: {e}',
  'green': 'グリーン', 'white': 'ホワイト', 'blue': 'ブルー', 'pink': 'ピンク', 'purple': 'パープル',
  'yellow': 'イエロー', 'orange': 'オレンジ', 'red': 'レッド', 'amber': 'アンバー', 'cyan': 'シアン', 'magenta': 'マゼンタ',

  // key editor
  'Key {n}': 'キー {n}',
  'Actions': '動作',
  'Press': '押す', 'Tap': 'タップ', 'Double tap': 'ダブルタップ', 'Hold': '長押し',
  'Follows the key: down while the key is down, without delay. Works together with the others.':
    'キーにそのまま従います: キーを押している間だけ押した状態になり、遅れはありません。ほかの動作と一緒に使えます。',
  'A short press: released before the hold time. Waits for the double-tap time if a double tap is set.':
    '短く押して離すこと (長押しの時間より前に離す)。ダブルタップを設定していると、ダブルタップの時間だけ待ちます。',
  'Two taps within the double-tap time.': 'ダブルタップの時間内に 2 回タップすること。',
  'The key is held longer than the hold time. Without a hold action, a long press counts as a tap.':
    '長押しの時間より長く押すこと。長押しを設定していなければ、長く押してもタップになります。',
  'Nothing': 'なし', 'Keyboard key': 'キーボードのキー', 'Media key': 'メディアキー', 'Mouse button': 'マウスのボタン',
  'Mouse move / scroll': 'マウス移動 / スクロール', 'Switch profile': 'プロファイル切替', 'Macro (sequence)': 'マクロ (連続操作)',
  'Click at a screen position': '画面の位置をクリック', 'Touch at a screen position': '画面の位置をタッチ', 'Swipe': 'スワイプ',
  'Advanced': '詳細',
  'Click, then press the key to use': 'クリックしてから、使うキーを押してください',
  'Press a key…': 'キーを押してください…',
  'Choose from a list': '一覧から選ぶ',
  'No key (modifiers only)': 'キーなし (修飾キーのみ)',
  'Letters': '文字', 'Digits': '数字', 'Function keys': 'ファンクションキー', 'Editing and navigation': '編集と移動',
  'Symbols': '記号', 'Modifier keys': '修飾キー', 'Number pad': 'テンキー', 'International': '各国語',
  'Volume up': '音量を上げる', 'Volume down': '音量を下げる', 'Mute': 'ミュート', 'Play / pause': '再生 / 一時停止',
  'Next track': '次の曲', 'Previous track': '前の曲', 'Stop': '停止', 'Screen brighter': '画面を明るく',
  'Screen darker': '画面を暗く', 'Back (browser)': '戻る (ブラウザー)', 'Forward (browser)': '進む (ブラウザー)',
  'Home (browser)': 'ホーム (ブラウザー)', 'Search': '検索',
  'Other (code)': 'その他 (コード)', 'HID consumer usage, 0..fff': 'HID Consumer の usage、0..fff',
  'Left': '左', 'Right': '右', 'Middle': '中', 'Back': '戻る', 'Forward': '進む', 'click': 'クリック',
  'Wheel': 'ホイール', 'Pan': '横スクロール', 'every': '間隔',
  'Repeat while held, every this many ms. 0: once.': '押している間、この間隔 (ms) で繰り返します。0: 1 回だけ。',
  'Scroll': 'スクロール', 'Mouse move': 'マウス移動',
  'Next profile': '次のプロファイル', 'Go to profile': 'プロファイルへ', 'Profile while held': '押している間だけ',
  'Profile {n} while held': '押している間 プロファイル {n}',
  'Touch while held': '押している間タッチ', 'Short tap': '短いタップ',
  'from': '始点', 'to': '終点', 'in': '時間', 'steps': '段階', 'Moves on the way (0 = 1)': '途中の移動の回数 (0 = 1)',
  'Macro': 'マクロ', 'Play once': '1 回再生', 'Repeat while held': '押している間くり返す', 'Start / stop on each press': '押すたびに開始 / 停止',
  'How many times': '回数',
  'Press down': '押す', 'Release': '離す', 'Wait': '待つ',
  'Move up': '上へ', 'Remove': '削除', '+ Add step': '+ 手順を追加',
  'Timing': 'タイミング', 'Hold after': '長押しまで', 'Double tap within': 'ダブルタップの間隔',
  'Empty: the default (hold 200 ms, double tap 250 ms).': '空欄: 既定値 (長押し 200 ms、ダブルタップ 250 ms)。',

  // light
  'Keycap light': 'キーキャップの光',
  'Mode': '光り方', 'Off': '消灯', 'Always on': '常時点灯', 'On press': '押したとき', 'Custom': 'カスタム',
  'Off: dark. Always on: one colour. On press: lit while the key is down, then it fades. Custom: any colours for key up and key down.':
    '消灯: 光りません。常時点灯: 1 色で光ります。押したとき: 押している間光り、離すと消えていきます。カスタム: 離しているときと押しているときの色を自由に選べます。',
  'Brightness of this colour (the device brightness applies on top)': 'この色の明るさ (本体の明るさがさらに掛かります)',
  'Key up': '離しているとき', 'Key down': '押しているとき', 'Other colour': 'ほかの色',
  'Fade out': 'フェード',
  'After the key is released, the light goes from the key-down colour back to the key-up colour in this time.':
    'キーを離したあと、この時間をかけて「押しているとき」の色から「離しているとき」の色に戻ります。',

  // all profiles
  'All profiles': 'すべてのプロファイル',
  'Lights off': '消灯まで',
  'The keycap lights fade out after this long without a key press, to save the battery. Any key brings them back.':
    '電池の節約のため、キーを押さない時間がこれだけ続くとキーキャップの光が消えます。どれかのキーを押すと戻ります。',
  'after 30 s (default)': '30 秒後 (既定)', 'after {n} s': '{n} 秒後', 'after {n} min': '{n} 分後', 'never': '消さない',
  'without a key press': 'キーを押さないまま',
  'Brightness': '明るさ', 'Status lights': '状態ランプ', 'Keycaps': 'キーキャップ',
  'The brightness is set on the device only (not part of these settings). The picture shows the colours at full brightness.':
    '明るさは本体だけで設定します (この設定には含まれません)。絵は最大の明るさの色で表示しています。',
  'Change on the device: hold the power button and press k1.': '変えるには本体で: 電源ボタンを押したまま k1 を押します。',

  // bottom bar, messages
  'No unwritten changes': '未書き込みの変更はありません',
  '1 change not written': '未書き込みの変更 1 件', '{n} changes not written': '未書き込みの変更 {n} 件',
  'Writing… {p}%': '書き込み中… {p}%', 'Resetting…': '初期化中…',
  'Import…': '読み込み…', 'Export': '書き出し', 'Reset to default…': '既定値に戻す…', 'Write to device': '本体に書き込む',
  'The settings are sent first and switched over at the end. If the connection breaks, the device keeps its previous settings.':
    '設定をすべて送ってから最後に切り替えます。途中で接続が切れても、本体は前の設定のままです。',
  'These settings cannot be written: {e}': 'この設定は書き込めません: {e}',
  'Written. The device uses the new settings now.': '書き込みました。本体は新しい設定で動いています。',
  'The device refused the settings ({e}) at {where}. Nothing was changed on the device.':
    '本体が設定を受け付けませんでした ({e}): {where}。本体の設定は変わっていません。',
  'Writing failed: {e}. The device keeps its previous settings.': '書き込みに失敗しました: {e}。本体は前の設定のままです。',
  'header': 'ヘッダー', 'parameter': '値', 'reserved byte': '予約バイト', 'action type': '動作の種類', 'macro steps': 'マクロの手順',
  'step op / delay': '手順の種類 / 待ち時間', 'length': '長さ', 'crc': 'CRC',
  'Reset to default?': '既定値に戻しますか?',
  'The device forgets all its settings (all profiles) and uses the built-in ones: keys a, b, c, no lights. Changes not written are lost too. Export first to keep a copy.':
    '本体はすべての設定 (全プロファイル) を消し、組み込みの設定 (キー a, b, c、光なし) に戻ります。未書き込みの変更も失われます。残したいときは先に書き出してください。',
  'Cancel': 'キャンセル', 'Reset': '戻す',
  'The device uses its default settings now.': '本体は既定の設定に戻りました。',
  'Reset failed: {e}': '既定値に戻せませんでした: {e}',
  'Imported "{f}". Not written to the device yet.': '「{f}」を読み込みました。まだ本体には書き込んでいません。',
  'Cannot import "{f}": {e}': '「{f}」を読み込めません: {e}',

  // the guide to the power button gestures (#guide)
  'Keyboard guide': '操作ガイド',
  'More': '詳しく',
  'Using the keyboard': '本体での操作', '‹ Back to settings': '‹ 設定に戻る', '3 s': '3 秒',
  'The power button with k1 / k2 switches the profile, turns the keyboard off, sets the brightness, pairs a Bluetooth host and shows the battery level. No key action can be given to the power button.':
    '電源ボタンと k1 / k2 の組み合わせで、プロファイルの切り替え・電源オフ・明るさ・Bluetooth のペアリング・電池残量の確認ができます。電源ボタンにはキーの動作を割り当てられません。',
  'The power button alone': '電源ボタンだけ', 'The power button + a key': '電源ボタン + キー',
  'In the brightness mode': '明るさ調整モードの中で', 'Resting on USB power': 'USB 給電で休んでいるとき',
  'Profile 1 → 2 → 3 → 4 → 1 …': 'プロファイル 1 → 2 → 3 → 4 → 1 …',
  'The new profile\'s light blinks white 3 times': '新しいプロファイルの位置が白く 3 回点滅',
  'Power off': '電源オフ', 'Held 3 s or longer, then released: the keyboard turns off': '3 秒以上押してから離すと電源が切れます',
  'A red bar grows (one more every 0.75 s). Release when all four are lit': '赤いバーが伸びる (0.75 秒ごと)。全部ついたら離す',
  'Not while on USB (two red blinks). A key or the power button turns it on again.':
    'USB につないでいる間は電源オフできません (赤く 2 回点滅)。キーか電源ボタンを押すと起動します。',
  'Brightness mode': '明るさ調整モード', 'Hold the power button, press k1 and release within 3 s.': '電源ボタンを押したまま k1 を押し、3 秒以内に離します。',
  'All four white while in the mode': 'モード中は 4 つとも白',
  'Bluetooth pairing': 'Bluetooth のペアリング',
  'Hold the power button and k1 for 3 s. The keyboard forgets the host of the current slot and waits for a new one.':
    '電源ボタンと k1 を 3 秒押し続けます。今のスロットのホストを忘れて、新しいホストを待ちます。',
  'Blue bar → blinks blue while waiting → two green blinks when connected': '青いバー → 待機中は青く点滅 → つながると緑に 2 回点滅',
  'Battery level': '電池残量', 'Hold the power button and press k2. Shown until released.': '電源ボタンを押したまま k2 を押します。離すまで表示します。',
  'One light per 25 %: green from 50 %, amber from 25 %, red below': '1 つ 25 %。50 % 以上は緑、25 % 以上は橙、それ未満は赤',
  '<b>k1</b> darker, <b>k2</b> brighter. Hold to keep changing; two blinks at either end.':
    '<b>k1</b> で暗く、<b>k2</b> で明るく。押し続けると続けて変わります。いちばん端で 2 回またたきます。',
  '<b>The power button</b> switches what is adjusted: the mode lights (all four white) ⇄ the key lights (keys white, mode lights off).':
    '<b>電源ボタン</b>で調整する対象を切り替え: モード LED (4 つが白) ⇄ キーの光 (キーが白、モード LED は消灯)。',
  'Ends after 3 s without a key; the brightness is saved on the keyboard.': '3 秒なにも押さないと終わり、明るさは本体に保存されます。',
  'Left unused on USB power, the keyboard rests. <b>Any key</b> shows the battery level, <b>another press</b> while it shows wakes the keyboard. Neither press is typed.':
    'しばらく使わずに USB につないでいると、キーボードは休止します。<b>どれかのキー</b>を押すと電池残量を表示し、表示中に<b>もう一度押す</b>と復帰します。この 2 回の押下は入力されません。',
  'Power button: {how}': '電源ボタン: {how}',
  'Short press': '短く押す', 'Hold 3 s': '3 秒押し続ける', 'Hold down': '押したまま', 'Switch target': '対象の切替',
  'Press k1': 'k1 を押す', 'Hold k1 too': 'k1 も押し続ける', 'Press k2': 'k2 を押す', 'Darker': '暗く', 'Brighter': '明るく',
};

// the language's own name (the language button)
const I18N_JA_NAME = '日本語';
