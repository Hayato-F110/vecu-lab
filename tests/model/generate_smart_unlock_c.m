function generate_smart_unlock_c(folder)
% モデル（SmartUnlock）から C を生成し、folder に置く。folder は、まだないものを渡す（前の結果を混ぜない）。
% 使う道具は Simulink Coder だけ（システムターゲット grt.tlc）。量産向けの Embedded Coder（ert.tlc）は使わない。
% 生成した C は、手書きの C と比べるためだけに使い、ECU には載せない
arguments
    folder (1,1) string
end
if isfolder(folder), error('smartUnlock:folder', '前の結果が残っている：%s', folder); end
mkdir(folder);
model = 'smart_unlock_model';
% 古いモデルから生成しないよう、毎回作り直す。使ったスクリプトも、結果と一緒に残す
here = fileparts(mfilename('fullpath'));
build_smart_unlock_model();
copyfile(fullfile(here, 'build_smart_unlock_model.m'), folder);
copyfile([mfilename('fullpath') '.m'], folder);

% 途中のファイルを、リポジトリの中に散らさない
work = fullfile(folder, 'work');
mkdir(work);
Simulink.fileGenControl('set', 'CacheFolder',work, 'CodeGenFolder',work);
restore = onCleanup(@() Simulink.fileGenControl('reset'));

load_system(fullfile(here, [model '.slx']));
closer = onCleanup(@() close_system(model, 0));
set_param(model, 'SystemTargetFile','grt.tlc', 'TargetLang','C', 'GenCodeOnly','on', ...
    'MatFileLogging','off', ...            % ファイルへの記録は、比べるのに要らない
    'ProdHWDeviceType','Intel->x86-64 (Linux 64)', ...   % 動かすのは開発用のイメージ（Linux）
    'GenerateReport','off');
% C の決まりのうち、Simulink Coder の設定で合わせられるもの。かっこ・字下げ・名前の形の設定は、Embedded Coder が要る
set_param(model, 'GenerateComments','on', ...
    'CommentStyle','Multi-line', ...       % コメントは /* */ だけにする
    'SimulinkBlockComments','on', ...      % どのブロックから作られたか
    'StateflowObjectComments','on', ...    % どの状態・矢印から作られたか
    'ForceParamTrailComments','on', ...    % 設定値の表に、使うブロックを書く
    'MaxIdLength',31);                     % C11 が、外から見える名前の区別を保証する長さ
slbuild(model);

% 生成した .c・.h だけを取り出す
code = fullfile(folder, 'code');
mkdir(code);
for kind = ["*.c" "*.h"]
    found = dir(fullfile(work, [model '_grt_rtw'], kind));
    for k = 1:numel(found), copyfile(fullfile(found(k).folder, found(k).name), code); end
end

% 道具の名前と版を残す（使用者の名前・ライセンスの番号は書かない）
fid = fopen(fullfile(folder, 'tools.txt'), 'w', 'n', 'UTF-8');
c = onCleanup(@() fclose(fid));
for name = ["matlab" "simulink" "stateflow" "simulinkcoder"]
    v = ver(name);
    if ~isempty(v), fprintf(fid, '%s %s %s\n', v.Name, v.Version, v.Release); end
end
end
