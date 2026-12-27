'use strict';
const $=id=>document.getElementById(id);
const data={
features:'游戏特色|Features|主な機能',
install:'安装指南|Installation|インストール',
packs:'可选增强包|Optional packs|追加パック',
title:'生化危机 代号：维罗妮卡 完全版|Resident Evil CODE: Veronica X|バイオハザード CODE:Veronica 完全版',
intro:'重返洛克福特岛。在 Windows 上用经典固定镜头探索，或切换到越肩视角，亲自控制瞄准方向。|Return to Rockfort Island. Explore with classic fixed cameras or aim over the shoulder, directly on Windows.|再びロックフォート島へ。固定カメラと肩越し視点を切り替えながら Windows で探索を楽しめます。',
download:'下载 Windows 版|Download for Windows|Windows 版を入手',
need:'187 MB · 需自备美版 PS2 ISO（SLUS-20184）|187 MB · Requires your own US PS2 ISO (SLUS-20184)|187 MB · 北米 PS2 版 ISO（SLUS-20184）が必要です',
system:'建议 Windows 10/11 x64、Direct3D 11 功能级别 11_0、Visual C++ v14 x64。预留 20 GB 及临时转换空间。|Recommended Windows 10/11 x64, Direct3D 11 feature level 11_0 and Visual C++ v14 x64. Allow 20 GB plus temporary space for conversion.|推奨環境は Windows 10/11 x64、Direct3D 11 機能レベル 11_0、Visual C++ v14 x64。空き容量 20 GB と変換用の一時領域が必要です。',
files:'全部发行文件|All release files|配布ファイル一覧',
verify:'在浏览器中校验安装器|Verify the installer in your browser|ブラウザーでインストーラーを検証',
privacy:'文件仅在本机读取，不会上传。预期 SHA-256 如下。|The file stays on your device. Expected SHA-256 below.|端末内だけで処理します。照合する SHA-256 は以下の通りです。',
choose:'选择安装器|Select installer|ファイルを選択',
help:'勾选想要的功能，按清单从 Google Drive 下载对应 ZIP。保留原名，无需解压。也可在启动器中补装。|Select features and download the listed ZIPs from Google Drive. Keep their names and leave them compressed. You can add packs later in the launcher.|必要な機能を選び、表示された ZIP を Google ドライブからダウンロードします。名前は変えず、展開もしないでください。ランチャーで後から追加できます。',
drive:'打开 Google Drive|Open Google Drive|Google ドライブを開く',
total:'选中资源大小|Selected download|選択した容量',
faq:'常见问题|Frequently asked questions|よくある質問',
guide:'查看详细说明|Read the guide|詳細ガイド',
issues:'问题与反馈 ↗|Issues and feedback ↗|不具合報告とご意見 ↗',
request:'关于 Claude 的使用请求|Claude usage request|Claude 利用に関するお願い',
notice:'非官方爱好者项目，与 CAPCOM 无隶属关系，未获官方背书。游戏素材与商标归各自权利人所有。|Unofficial fan project. No affiliation with or endorsement by CAPCOM. Game assets and trademarks belong to their respective owners.|非公式のファンプロジェクトです。株式会社カプコンとは関係がなく、同社の公認を受けていません。素材、商標の権利は各権利者に帰属します。',
checking:'正在本机校验…|Checking locally…|端末内で検証中…',
good:'校验通过，与 v1.0.9 一致。|Verified against v1.0.9.|v1.0.9 と一致しました。',
bad:'校验失败，请勿运行。|Mismatch. Do not run this file.|一致しません。実行しないでください。',
fail:'请改用校验脚本。|Use the verification script.|確認用スクリプトをご利用ください。',
dc:'高清照片需先导入 DC 初版第一盘。|HD photos require Dreamcast Disc 1.|高解像度写真にはドリームキャスト初版のディスク 1 が必要です。',
none:'基础游戏无需增强包。|No extra packs required.|追加パックなしで遊べます。',
c1:'两种视角|Two perspectives|2 つの視点',
b1:'F10 切换镜头。越肩模式用 WASD 移动，鼠标右键瞄准，左键射击。支持自定义手柄按键。|Press F10 to switch views. Move with WASD, aim with the right mouse button and fire with the left. Controller bindings are customizable.|F10 で視点を変更。肩越し視点では WASD で移動し、右クリックで狙い、左クリックで発砲します。ゲームパッドの設定も変更できます。',
c2:'从 4:3 到 16:9|From 4:3 to 16:9|4:3 から 16:9 まで',
b2:'保留原始画幅，或安装高清界面与宽屏背景。窗口大小和渲染分辨率可以分别调整。|Keep the original frame or add widescreen backgrounds and HD menus. Set window and rendering resolutions independently.|原作の画面比率に加え、ワイド背景と高解像度 UI に対応。ウィンドウと描画の解像度を個別に設定できます。',
c3:'18 种语言|18 languages|18 言語に対応',
b3:'安装器和启动器跟随系统语言。使用中文游戏文本和字幕，请安装文字包。|The installer and launcher follow Windows. Select game language separately and add the text pack for translations and subtitles.|インストーラーとランチャーは Windows の表示言語に合わせて起動します。日本語で遊ぶには翻訳パックを追加してください。',
s1:'下载 EXE 和下方两份校验文件，放在同一目录。运行 Verify-SHA256.cmd，确认显示 SHA-256 OK。|Save the EXE and both verification files below in one folder. Run Verify-SHA256.cmd and check for SHA-256 OK.|EXE と下の確認用ファイル 2 点を同じフォルダーに保存し、Verify-SHA256.cmd で SHA-256 OK を確認します。',
s2:'运行安装器，选择可写目录和合法取得的 PS2 美版 ISO。其他镜像可以留空。|Run the installer. Choose a writable folder and a US PS2 ISO made from your own disc where permitted. Other discs are optional.|インストーラーで書き込み可能なフォルダーと、ご自身の北米 PS2 版ディスクから法令の範囲内で作成した ISO を指定します。',
s3:'按需选择增强包。通过桌面快捷方式或 NativeLauncher.exe 选择语言与分辨率，启动游戏。|Select any packs. Use the shortcut or NativeLauncher.exe to set language and resolution and start the game.|追加パックを選び、ショートカットか NativeLauncher.exe を開いて言語と解像度を設定し、ゲームを開始します。',
o0:'译文与字幕|Translations and subtitles|翻訳と字幕',
o1:'16:9 宽屏与高清界面|16:9 widescreen and HD menus|16:9 ワイド画面と高解像度 UI',
o2:'高清 CG 影片|HD movies|HD ムービー',
o3:'日版标题语音|Japanese title voice|日本版タイトルコール',
o4:'DC 高清照片|HD Dreamcast photos|ドリームキャスト版の高解像度写真',
q1:'是否需要模拟器？|Do I need an emulator?|エミュレーターは必要ですか？',
a1:'无需模拟器。游戏在 Windows 上原生运行。安装器从你自己的美版 PS2 光盘镜像导入游戏数据。|No. The game runs natively on Windows. The installer imports data from your own US PS2 disc image.|不要です。Windows 上で直接動作します。ゲームデータは北米 PS2 版のディスクイメージから取り込みます。',
q2:'如何补充其他版本的内容？|How do I add content from other editions?|他機種の内容を利用するには？',
a2:'在启动器中选择 DC 美版初版的 CUE 及配套三轨 BIN，可导入人物细节和对决演出。美版 Wii《暗黑历代记》SBDE08 Rev 0 的 RVZ 提供九套外观。|Import the original US Dreamcast CUE files with three BIN tracks each for character details and an alternate confrontation. The US Wii disc of The Darkside Chronicles (SBDE08 Rev 0, RVZ) supplies nine appearances.|北米ドリームキャスト初版の CUE と各 3 本の BIN からキャラクター表現や対決シーンを取り込めます。北米 Wii 版ダークサイド・クロニクルズ（SBDE08 Rev 0、RVZ）では 9 種類の外見を使用できます。',
q3:'如何保留存档和设置？|How do I keep saves and settings?|セーブと設定を引き継ぐには？',
a3:'退出程序并备份 saves、config.ini 和 launcher.lang，安装时选回原公开版目录。|Exit and back up saves, config.ini and launcher.lang. Select the existing public installation folder.|ゲームを終了し、saves、config.ini、launcher.lang をバックアップして、既存の公開版フォルダーを指定してください。'
};
const packs=[['text'],['ui','textures'],['movies'],['audio'],['dc-hd']],sizes={text:5004025,ui:320519843,textures:33327221,movies:4724944989,audio:191883,'dc-hd':4250713};
let language=new URLSearchParams(location.search).get('lang')||navigator.language.slice(0,2);
const langs=['zh','en','ja'];
if(!langs.includes(language))language='en';
let text={},checked=new Set(),verified='';
const size=b=>b>=1e9?(b/1e9).toFixed(2)+' GB':b>=1e6?(b/1e6).toFixed(1)+' MB':Math.ceil(b/1000)+' KB';
function pick(){
 const files=[...checked].flatMap(i=>packs[i]);
 $('total').textContent=size(files.reduce((s,k)=>s+sizes[k],0));
 $('selected').textContent=files.length?files.map(n=>'recvx-'+n+'-v1.0.'+(n==='text'?9:0)+'.zip').join('\n')+(checked.has(4)?'\n'+text.dc:''):text.none;
}
function el(tag,str=''){let e=document.createElement(tag);e.textContent=str;return e}
function render(){
 text=Object.fromEntries(Object.entries(data).map(([k,v])=>[k,v.split('|')[langs.indexOf(language)]]));
 $('lang').value=language;document.documentElement.lang=language==='zh'?'zh-CN':language;
 document.title='RECVX Native · '+text.title;
 document.querySelectorAll('[data-i]').forEach(e=>e.textContent=text[e.dataset.i]);
 $('guide').href='https://github.com/alexpad308/recvx-native/blob/main/README'+(language==='zh'?'':'.'+language)+'.md';
 $('status').textContent=text[verified]||'';
 $('steps').replaceChildren(...[1,2,3].map(s=>el('li',text['s'+s])));
 $('cards').replaceChildren();$('questions').replaceChildren();
 for(let i=1;i<4;i++){
  let a=el('article');a.append(el('small','0'+i+' / 03'),el('h3',text['c'+i]),el('p',text['b'+i]));$('cards').append(a);
  let q=el('details');q.append(el('summary',text['q'+i]),el('p',text['a'+i]));$('questions').append(q);
 }
 $('options').replaceChildren(...packs.map((ns,i)=>{
  let l=el('label'),c=el('input');c.type='checkbox';c.checked=checked.has(i);
  c.onchange=()=>{if(c.checked)checked.add(i);else checked.delete(i);pick()};
  l.append(c,el('span',text['o'+i]),el('small',size(ns.reduce((v,k)=>v+sizes[k],0))));return l
 }));pick();
}
$('lang').onchange=e=>{language=e.target.value;history.replaceState(null,'','?lang='+language+location.hash);render()};
$('verify').onclick=()=>$('input').click();
$('input').onchange=async e=>{
 const file=e.target.files[0];if(!file)return;
 $('verify').disabled=true;verified='checking';$('status').textContent=text.checking;
 try{
 verified='bad';
 if(file.size===186943586){
 const hash=await crypto.subtle.digest('SHA-256',await file.arrayBuffer());
 if(Array.from(new Uint8Array(hash),b=>b.toString(16).padStart(2,'0')).join('')===document.querySelector('#install code').textContent)verified='good';
 }
 }catch{verified='fail'}
 $('status').textContent=text[verified];$('verify').disabled=false;e.target.value='';
};
render();
