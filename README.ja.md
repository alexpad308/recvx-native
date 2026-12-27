# RECVX Native

[简体中文](README.md) · [English](README.en.md) · [日本語](README.ja.md)

**『バイオハザード CODE:Veronica 完全版』Windows ネイティブ移植** · v1.0.9 · Windows x64 · Direct3D 11

ロックフォート島を、オリジナルの固定カメラでも、肩越し視点でも探索できます。Windows 上で直接動作し、エミュレーターは不要です。

[Windows 版をダウンロード](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.9) · [追加パック（Google ドライブ）](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [ソースからビルド](#ソースからビルド)

> **北米 PS2 版のディスクイメージ（SLUS-20184、ISO 形式）が必要です。** 法令の範囲内で、ご自身のディスクから作成してください。インストーラーとリポジトリにディスクイメージは含まれません。ドリームキャスト版と Wii 版は任意です。

## 主な機能

- **視点と操作**　`F10` で視点を切り替えます。肩越し視点では `WASD` で移動し、マウスで視点を操作します。右ボタンを押しながら狙い、左クリックで発砲します。キーやゲームパッドの割り当ても変更できます。
- **画面設定**　ウィンドウ表示とボーダーレス全画面表示に対応し、描画解像度を個別に設定できます。4:3 のほか、UI と背景の両パックを導入すると 16:9 で遊べます。
- **言語と字幕**　インストーラーとランチャーは 18 言語に対応し、初期設定では Windows の表示言語を使用します。ゲーム内の言語は個別に選択できます。日本語の翻訳と字幕には `text` パックが必要です。
- **追加要素**　ドリームキャスト初版のキャラクター表現や対決シーン、Wii 版をもとにした 9 種類の外見を選べます。

## インストールと起動

推奨環境は Windows 10 または 11（x64）、Direct3D 11 機能レベル 11_0 対応の GPU、[Visual C++ v14 x64 ランタイム](https://aka.ms/vc14/vc_redist.x64.exe) です。20 GB の空き容量に加え、変換用の一時領域を確保してください。

1. `recvx-native-public-109-setup.exe`、`SHA256SUMS.txt`、`Verify-SHA256.cmd` を同じフォルダーに保存します。確認用スクリプトを実行し、`SHA-256 OK` と表示されることを確認します。
2. インストーラーで言語と書き込み可能な専用フォルダーを選び、ディスク選択画面で北米 PS2 版の ISO を指定します。
3. 追加リソースの 2 ページで必要な ZIP を選びます。ファイル名は変更せず、展開もしないでください。デスクトップショートカットの作成は初期設定で有効です。
4. 保存先を確認してインストールします。ショートカットまたは `NativeLauncher.exe` を開き、ゲームの言語、ウィンドウサイズ、描画解像度を選んで起動します。

更新時はゲームとランチャーを終了し、`saves/`、`config.ini`、`launcher.lang` をバックアップしてから、公開版の既存フォルダーを指定します。取り込み済みのディスクデータはそのまま利用できます。翻訳と字幕には `recvx-text-v1.0.9.zip`、ほかの 5 パックには v1.0.0 を使用します。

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
