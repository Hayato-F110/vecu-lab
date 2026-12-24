function cov = run_smart_unlock_model(inCsv, outCsv, ts)
% 入力の CSV（request,door,speed）でモデルを動かし、出力の CSV（lock,fault,deny,motion,state）を書く。
% ts は周期［秒］。省くと 0.01。入力の1行目が最初の周期で、n 行の入力に n 行の出力を返す。
arguments
    inCsv  (1,1) string
    outCsv (1,1) string
    ts     (1,1) double = 0.01
end
model = 'smart_unlock_model';
here = fileparts(mfilename('fullpath'));

% 10秒を整数の周期で表せないと「ちょうど10秒」が決まらないので、近い値に丸めず断る
n10 = 10/ts;
if ~(isfinite(ts) && ts > 0) || round(n10) < 1 || abs(n10-round(n10)) > 1e-9*n10
    error('smartUnlock:period', '周期 %g 秒では、10秒を整数の周期で表せない', ts);
end

% 列の並びの取り違えを防ぐため、見出しも確かめる
lines = readlines(inCsv);
if strtrim(lines(1)) ~= "request,door,speed"
    error('smartUnlock:header', '入力の見出しが request,door,speed ではない');
end
in = readmatrix(inCsv, 'NumHeaderLines', 1, 'Delimiter', ',');
if isempty(in) || size(in,2) ~= 3 || ~all(ismember(in(:,1),[0 1])) || ...
        ~all(ismember(in(:,2),0:2)) || ~all(ismember(in(:,3),[0:250 254]))
    error('smartUnlock:input', '入力に、決まりにない値・空の行・列の数の違いがある');
end
n = size(in,1);

% 時刻を付けずに渡し、1周期に1行ずつ読ませる（時刻の小数の誤差で、行がずれるのを防ぐ）
u.time = [];
names = {'request','door','speed'};
for k = 1:3
    u.signals(k).values = uint8(in(:,k));
    u.signals(k).dimensions = 1;
    u.signals(k).label = names{k};
end

if ~bdIsLoaded(model)
    load_system(fullfile(here, [model '.slx']));
    closer = onCleanup(@() close_system(model, 0)); %#ok<NASGU> 自分で開いたときだけ閉じる
end
si = Simulink.SimulationInput(model);
si = si.setVariable('Ts', ts, 'Workspace', model);   % 10秒の周期の数は、モデルの中で Ts から決まる
si = si.setExternalInput(u);
% 最後の周期の時刻が小数の誤差で落ちないよう、半周期だけ長くする（増えないことは下で確かめる）
si = si.setModelParameter('StopTime', sprintf('%.17g', (n-0.5)*ts));
so = sim(si);
if nargout > 0, cov = so.covdata; end   % run_all_records.m がカバレッジを足し合わせる

out = zeros(n,5);
order = {'lock','fault','deny','motion','state'};
for k = 1:5
    d = so.yout.getElement(order{k}).Values.Data;
    if numel(d) ~= n
        error('smartUnlock:rows', '出力 %s の行数 %d が、入力の行数 %d と違う', order{k}, numel(d), n);
    end
    out(:,k) = double(d(:));
end
fid = fopen(outCsv, 'w');
if fid < 0, error('smartUnlock:write', '出力の CSV を開けない'); end
c = onCleanup(@() fclose(fid));
fprintf(fid, 'lock,fault,deny,motion,state\n');
fprintf(fid, '%d,%d,%d,%d,%d\n', out');
end
