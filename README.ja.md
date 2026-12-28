# RECVX Native

[简体中文](docs/README.zh-CN.md) · [繁體中文](docs/README.zh-TW.md) · [English](docs/README.en.md) · [日本語](docs/README.ja.md) · [한국어](docs/README.ko.md) · [العربية](docs/README.ar.md) · [Čeština](docs/README.cs.md) · [Deutsch](docs/README.de.md) · [Español (España)](docs/README.es.md) · [Español (Latinoamérica)](docs/README.es-419.md) · [Français](docs/README.fr.md) · [Italiano](docs/README.it.md) · [Polski](docs/README.pl.md) · [Português (Brasil)](docs/README.pt-BR.md) · [Português (Portugal)](docs/README.pt-PT.md) · [Русский](docs/README.ru.md) · [Türkçe](docs/README.tr.md) · [Українська](docs/README.uk.md)

**『バイオハザード CODE:Veronica 完全版』Windows ネイティブ移植** · v1.0.19 · Windows x64 · Direct3D 11

ロックフォート島を、オリジナルの固定カメラでも、肩越し視点でも探索できます。Windows 上で直接動作し、エミュレーターは不要です。

[Windows 版をダウンロード](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [追加パック（Google ドライブ）](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [ソースからビルド](#ソースからビルド)

> **北米 PS2 版のディスクイメージ（SLUS-20184、ISO 形式）が必要です。** 法令の範囲内で、ご自身のディスクから作成してください。インストーラーとリポジトリにディスクイメージは含まれません。ドリームキャスト版と Wii 版は任意です。

## [リリースノート · v1.0.19](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.19)

- **カウントダウンと表示**　研究所の毒ガスのカウントダウン終了時や、自爆時に画面が白くなったあとにエラーが発生することがある問題を修正しました。一部の表示倍率で英語版の監視モニターの選択肢が正しく表示されない問題も修正しました。
- **アイテムとショートカット**　空のアイテム欄に余分な文字が残らないようにしました。同種の武器も弾の種類や所持品内の並び順で区別し、個別に登録できます。以前の設定も読み込めます。
- **クラシック操作**　左スティックまたはテンキーの `8 / 5 / 4 / 6` で、画面の上下左右に移動できます。初期設定では走り、移動中にダッシュボタンを押すと歩きに切り替わります。走ったまま箱を押せるようになりました。方向キーや矢印キー、WASD では従来のラジコン操作が使えます。
- **音楽鑑賞**　設定画面から、取り込んだゲームの楽曲を再生できます。お気に入り登録、シーク、リストのリピート再生、バックグラウンド再生、子守歌に合わせた歌詞表示に対応しました。
- **戦闘とクリアランク**　武器を構えてから攻撃ボタンを押し続けると、武器ごとの間隔で連続攻撃できます。ボウガンの 3 本同時発射時のばらつきを抑えました。ハードではゾンビの配置や強さを調整し、HP が 2 以上なら通常攻撃で致命傷を受けても HP が 1 残ります。最高ランクの表記は S になり、採点基準と報酬の条件は変わりません。
- **不具合修正**　バンダースナッチにつかまれた際にゲームが終了する場合がある問題、毒状態での階段の昇降、アイテム使用時のメッセージ欠落を修正しました。戦車のある中庭でのゾンビ犬の追跡、4:3 の HD メニュー、イベント字幕、効果音のタイミング、衣装変更時の銃の構えも改善しました。

## 主な機能

**[機能ガイドと初期キー設定](docs/README.ja.md)** · [プロジェクトサイト](https://recvx.com/?lang=ja)

- **映像と音声**　ウィンドウと内部描画の解像度を別々に設定でき、4K、ワイド表示、高画質ムービーに対応。カットごとに霧を軽減し、周囲の照明や輪郭に沿った柔らかい影を追加できます。原作の 4:3 や影も選べます。
- **操作と言語**　F10 で固定カメラと肩越し視点を切り替えます。キーとパッドの個別設定、肩切り替え、武器のショートカット、PS5 DualSense のアダプティブトリガーに対応。ゲーム、ランチャー、インストーラーは 18 言語に対応し、Windows の表示言語に合わせられます。
- **セーブとスキップ**　従来のタイプライターに加え、リボンを使わず入室時の状態を保存できます。ドアと階段は手動または自動でスキップでき、イベントの省略は別に設定できます。
- **戦闘と難易度**　ハードでは敵の体力や攻撃力を調整。確率によるヘッドショット、ハンドガン強化、頭部や脚の欠損演出を個別に設定できます。バトルゲームは 3 視点に対応。v1.0.19 ではマーセナリーズを選んでも警告音のみでプレイできません。
- **タイムアタックと練習**　LiveSplit タイマーを内蔵し、区間タイムを自動計測します。無敵、体力保護、弾数無限を選べます。所持品の編集や部屋移動を使うと練習扱いになり、記録と報酬は無効になります。
- **キャラクターと特典**　操作キャラクターと登場人物の外見を別々に指定できます。Wii 版の外見 9 種のほか、ドリームキャスト初版のスティーブの髪型、ウェスカーの写真、アレクシアとの対決演出を選べます。

## インストールと起動

推奨環境は Windows 10 または 11（x64）、Direct3D 11 機能レベル 11_0 対応の GPU、[Visual C++ v14 x64 ランタイム](https://aka.ms/vc14/vc_redist.x64.exe) です。20 GB の空き容量に加え、変換用の一時領域を確保してください。

1. `recvx-native-public-119-setup.exe`、`SHA256SUMS.txt`、`Verify-SHA256.cmd` を同じフォルダーに保存します。確認用スクリプトを実行し、`SHA-256 OK` と表示されることを確認します。
2. インストーラーで言語と書き込み可能な専用フォルダーを選び、ディスク選択画面で北米 PS2 版の ISO を指定します。
3. 追加リソースの 2 ページで必要な ZIP を選びます。ファイル名は変更せず、展開もしないでください。デスクトップショートカットの作成は初期設定で有効です。
4. 保存先を確認してインストールします。ショートカットまたは `NativeLauncher.exe` を開き、ゲームの言語、ウィンドウサイズ、描画解像度を選んで起動します。

更新時はゲームとランチャーを終了し、`saves/`、`config.ini`、`launcher.lang` をバックアップしてから、公開版の既存フォルダーを指定します。取り込み済みのディスクデータはそのまま利用できます。翻訳と字幕には `recvx-text-v1.0.18.zip`、ほかの 5 パックには v1.0.0 を使用します。

## 追加パックとディスク

[追加パックをダウンロード](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing)。ランチャーから各パックの追加、無効化、復元、検証ができます。ボタンアイコンは配布版に含まれています。追加パックなしでもプレイできます。

| ページ | パック | 内容 |
| --- | --- | --- |
| 1 | `movies` | HD ムービー。未導入時は原作の映像を再生 |
| 1 | `ui` | 高解像度のメニュー、アイテム画像、UI |
| 1 | `textures` | ワイド画面用の背景。`ui` と併用 |
| 1 | `text` | ゲーム内の翻訳と字幕 |
| 2 | `audio` | 日本版タイトルコール |
| 2 | `dc-hd` | ドリームキャスト版の高解像度写真。先にディスク 1 を取り込んでください |

北米ドリームキャスト初版は、各ディスクの CUE と 3 本の BIN を同じフォルダーに置いてください。ディスク 1 からスティーブの初版の髪型とスティーブ、ウェスカーの画像を、ディスク 2 からウェスカーとアレクシアの対決シーンを取り込めます。北米 Wii 版『バイオハザード／ダークサイド・クロニクルズ』（SBDE08 Rev 0、RVZ）では 9 種類の外見を利用できます。後からランチャーで取り込むこともできます。外見を次回以降も使用するにはゲーム内で設定を保存してください。

## ソースからビルド

このリポジトリには公開版ゲームクライアントのソースが含まれます。インストーラー、ランチャー、ディスク取り込みツールは別管理です。Python 3.11 以降、Visual Studio 2026 の MSVC x64、Windows SDK、CMake 4.2 以降を用意してください。ソースのルートで以下を実行し、ISO のパスはご自身の環境に合わせて変更します。復元スクリプトは[固定リビジョン](submodules.json)と[入力ファイルのハッシュ](deps/manifests/source-inputs.json)を照合します。

~~~powershell
python tools/build/restore_source_inputs.py --fetch
python tools/build/restore_source_inputs.py --check
python tools/build/fetch_movie_ffmpeg.py
python tools/build/prepare_livesplit.py --download
cmake --preset native_x64
cmake --build --preset native_debug
.\source\build\stage\x64\Debug\bin\recvx_native-public.exe "D:\Games\SLUS-20184.iso"
~~~

[SDK 一覧](deps/manifests/runtime-packages.json)と[初期設定](native/config/default.ini)も参照してください。別途ライセンスが必要なボタン画像がない場合はキー名が表示されます。

## 謝辞とライセンス

[recvx-decomp](https://github.com/AshfordFamily/recvx-decomp)、[recvx-enhanced-port](https://github.com/aikatore/recvx-enhanced-port) の開発者と協力者の皆様に感謝します。本作は非公式のファンプロジェクトであり、株式会社カプコンとは関係がなく、同社の公認を受けていません。原作、キャラクター、商標、素材の権利は各権利者に帰属します。利用する権利をお持ちのデータのみをご使用ください。

独自のクライアントコード、ビルドスクリプト、付属文書には [GPL-3.0-or-later](LICENSE) が適用されます。[適用範囲と出典](NOTICE.md)、[第三者ライセンス](deps/licenses/)、[フォントの表記](native/resources/fonts/)をご確認ください。ゲームデータや別途許諾された素材は対象外です。

**Claude を利用される方へ**　コード、プロンプト、すべてのテキスト、配布物を含む本プロジェクトの内容を Claude に読み込ませたり利用させたりしないようお願いします。[詳細](CLAUDE.md)。これは任意のお願いであり、ライセンスの追加条件ではありません。
