function build_smart_unlock_model()
% smart_unlock_model.slx を一から作る。何度流しても同じ中身になる（手で直さず、ここを直して作り直す）。
% 構成：入力 → InputJudge（車速の判定と、要求を断る判定）→ SmartUnlock（4つの状態の Chart）→ 出力
here = fileparts(mfilename('fullpath'));
model = 'smart_unlock_model';
if bdIsLoaded(model), close_system(model, 0); end   % 前に作ったものを混ぜない
new_system(model);
load_system(model);

% 周期 Ts はここだけに置く。10秒の周期の数は Ts から計算するので、Ts を変えても10秒は変わらない
ws = get_param(model, 'ModelWorkspace');
ws.assignin('Ts', 0.01);
set_param(model, 'SolverType','Fixed-step', 'Solver','FixedStepDiscrete', 'FixedStep','Ts', ...
    'StartTime','0', 'StopTime','20', 'SaveOutput','on', 'SaveFormat','Dataset', ...
    'SaveTime','on', 'ReturnWorkspaceOutputs','on', 'LimitDataPoints','off');

% --- 最上位の入出力
inNames = {'request','door','speed'};
for k = 1:3
    add_block('simulink/Sources/In1', [model '/' inNames{k}], ...
        'OutDataTypeStr','uint8', 'SampleTime','Ts', 'Interpolate','off', 'PortDimensions','1');
end
build_judge(model);
add_block('simulink/Sources/Constant', [model '/TimeoutCycles'], ...
    'Value','uint32(round(10/Ts))', 'SampleTime','Ts', ...
    'Position',[0 0 170 40]);   % 整数で数えるので、小数の誤差がたまらない
build_chart(model);
outNames = {'lock','fault','deny','motion','state'};
for k = 1:5
    add_block('simulink/Sinks/Out1', [model '/' outNames{k}], 'SampleTime','Ts');
end

% ドアが分からない間は故障（SWR-006）。状態によらないので Chart の外に置く
add_block('simulink/Logic and Bit Operations/Compare To Constant', [model '/DoorUnknown'], ...
    'relop','==', 'const','0', 'OutDataTypeStr','uint8');

c = @(a,b) add_line(model, a, b, 'autorouting','smart');
c('request/1','InputJudge/1');   c('speed/1','InputJudge/2');
c('InputJudge/1','SmartUnlock/1'); c('door/1','SmartUnlock/2'); c('TimeoutCycles/1','SmartUnlock/3');
c('SmartUnlock/1','lock/1');     c('SmartUnlock/2','state/1');
c('door/1','DoorUnknown/1');     c('DoorUnknown/1','fault/1');
c('InputJudge/2','deny/1');      c('InputJudge/3','motion/1');
name_lines(model, 'lock','fault','deny','motion','state');
Simulink.BlockDiagram.arrangeSystem(model);

save_system(model, fullfile(here, [model '.slx']));
close_system(model, 0);
end

function build_judge(model)
% 車速から、車の状態（motion）と断る理由（reason）を決め、要求があるときだけ断る（SWR-043、SWR-036）
s = [model '/InputJudge'];
add_block('simulink/Ports & Subsystems/Subsystem', s);
Simulink.SubSystem.deleteContents(s);
add_block('simulink/Sources/In1', [s '/request']);
add_block('simulink/Sources/In1', [s '/speed']);
k = @(n,v) add_block('simulink/Sources/Constant', [s '/' n], 'Value', ['uint8(' v ')'], 'SampleTime','Ts');
k('MOTION_UNKNOWN','0'); k('MOTION_STOPPED','1'); k('MOTION_DRIVING','2');
k('REASON_NONE','0');    k('REASON_DRIVING','1'); k('REASON_UNKNOWN','2'); k('NO_DENY','0');
w = @(n,th) add_block('simulink/Signal Routing/Switch', [s '/' n], ...
    'Criteria','u2 >= Threshold', 'Threshold',th);
% 5 km/h 以上は走行中。251 以上は「分からない」（決まりの値は 254 だけ。ほかの値も安全な側に倒す）
w('MotionByLimit','5');  w('MotionByValid','251');
w('ReasonByLimit','5');  w('ReasonByValid','251');
w('DenyIfRequested','1');
add_block('simulink/Logic and Bit Operations/Compare To Constant', [s '/NoReason'], ...
    'relop','==', 'const','0', 'OutDataTypeStr','boolean');
add_block('simulink/Logic and Bit Operations/Compare To Constant', [s '/Requested'], ...
    'relop','==', 'const','1', 'OutDataTypeStr','boolean');
add_block('simulink/Logic and Bit Operations/Logical Operator', [s '/Accept'], 'Operator','AND');
for n = {'unlock','deny','motion'}
    add_block('simulink/Sinks/Out1', [s '/' n{1}]);
end
c = @(a,b) add_line(s, a, b, 'autorouting','smart');
c('MOTION_DRIVING/1','MotionByLimit/1'); c('speed/1','MotionByLimit/2'); c('MOTION_STOPPED/1','MotionByLimit/3');
c('MOTION_UNKNOWN/1','MotionByValid/1'); c('speed/1','MotionByValid/2'); c('MotionByLimit/1','MotionByValid/3');
c('REASON_DRIVING/1','ReasonByLimit/1'); c('speed/1','ReasonByLimit/2'); c('REASON_NONE/1','ReasonByLimit/3');
c('REASON_UNKNOWN/1','ReasonByValid/1'); c('speed/1','ReasonByValid/2'); c('ReasonByLimit/1','ReasonByValid/3');
c('ReasonByValid/1','DenyIfRequested/1'); c('request/1','DenyIfRequested/2'); c('NO_DENY/1','DenyIfRequested/3');
c('ReasonByValid/1','NoReason/1');       c('request/1','Requested/1');
c('Requested/1','Accept/1');             c('NoReason/1','Accept/2');
c('Accept/1','unlock/1'); c('DenyIfRequested/1','deny/1'); c('MotionByValid/1','motion/1');
Simulink.BlockDiagram.arrangeSystem(s);
end

function build_chart(model)
% 要求の表を、4つの状態と矢印で描く
path = [model '/SmartUnlock'];
add_block('sflib/Chart', path);
ch = find(sfroot, '-isa','Stateflow.Chart', 'Path', path);
ch.ActionLanguage = 'MATLAB';
ch.ChartUpdate = 'DISCRETE';
ch.SampleTime = 'Ts';
% 最初の周期から入力を処理させる（これがないと、最初の周期は「起動」に入るだけで1周期遅れる）
ch.ExecuteAtInitialization = true;

data(ch,'unlock','Input','boolean');  data(ch,'door','Input','uint8');  data(ch,'timeout','Input','uint32');
data(ch,'lock','Output','uint8','0'); data(ch,'state','Output','uint8','0');
data(ch,'CLOSED','Constant','uint8','1'); data(ch,'OPEN','Constant','uint8','2');
data(ch,'LOCK','Constant','uint8','1');   data(ch,'UNLOCK','Constant','uint8','2');

% 配置：左上=起動、右上=施錠、左下=解錠のまま、右下=待ち
sInit   = st(ch, [ 200  120 260 120], 'Init',   '起動（待つ）',       0);
sLocked = st(ch, [1100  120 260 120], 'Locked', '施錠',               1);
sWait   = st(ch, [1100  640 260 360], 'Wait',   '待ち（10秒を数える）', 2);
sHold   = st(ch, [ 200  640 260 360], 'Hold',   '解錠のまま',         3);

t0 = Stateflow.Transition(ch);   % 最初に入る状態
t0.Destination = sInit; t0.DestinationOClock = 0;
t0.SourceEndpoint = [330 60]; t0.MidPoint = [330 90];

% 解錠の要求：ドアが開なら「解錠のまま」、閉・不明なら「待ち」（どの状態からも同じ）
toWait = sprintf('[unlock && door ~= OPEN]\n{lock = UNLOCK;}');
toHold = sprintf('[unlock && door == OPEN]\n{lock = UNLOCK;}');

% 引数：始め, 終わり, 順番, 文字, 始点と終点の時計の位置(0〜12), 文字の左上
tr(ch, sInit,   sWait, 1, toWait, [4.6 10.9], [ 788 390]);
tr(ch, sInit,   sHold, 2, toHold, [6 0],      [ 120 420]);
tr(ch, sInit,   sLocked, 3, sprintf('[door == CLOSED]\n{lock = LOCK;}'), [3 9], [690 130]);
tr(ch, sLocked, sWait, 1, toWait, [5.5 0.5],  [1310 420]);
tr(ch, sLocked, sHold, 2, toHold, [7.4 1.1],  [ 368 380]);

tr(ch, sWait, sWait, 1, toWait, [2 4],        [1450 800], [1430 820]);
tr(ch, sWait, sHold, 2, toHold, [9.9 2.1],    [ 690 668]);
tr(ch, sWait, sHold, 3, '[door == OPEN]', [9.3 2.7], [690 760]);
% after(n, tick) は、待ちに入った（入り直した）周期を0として、n 周期目に成り立つ
tr(ch, sWait, sLocked, 4, sprintf('[after(timeout, tick) && ...\n door == CLOSED]\n{lock = LOCK;}'), [11.5 6.5], [1018 300]);
tr(ch, sWait, sHold, 5, '[after(timeout, tick)] % 残るのは、ドアが不明のとき', [8.7 3.3], [690 830]);

tr(ch, sHold, sWait, 1, toWait, [3.9 8.1],    [ 690 936]);
tr(ch, sHold, sHold, 2, toHold, [8 10],       [ -60 800], [130 820]);

% 調べる順番（要求の優先：解錠の要求 → ドアが開 → 10秒）を付けて、そのとおりに付いたかを確かめる。
% 違う順番のまま動くと、同じ周期に重なったときの結果が変わるため
all = find(ch, '-isa','Stateflow.Transition')';
for k = 1:5
    for t = all
        if ~isempty(t.Source) && strcmp(t.Tag, num2str(k)), t.ExecutionOrder = k; end
    end
end
for t = all
    if ~isempty(t.Source)
        assert(t.ExecutionOrder == str2double(t.Tag), '矢印の順番が違う：%s', t.LabelString);
    end
end
end

function data(ch, name, scope, type, init)
d = Stateflow.Data(ch);
d.Name = name; d.Scope = scope; d.DataType = type;
if nargin > 4, d.Props.InitialValue = init; end
end

function s = st(ch, pos, name, ja, code)
s = Stateflow.State(ch);
s.Position = pos; s.FontSize = 16;
s.LabelString = sprintf('%s\n%% %s\nen: state = uint8(%d);', name, ja, code);
end

function tr(ch, a, b, order, label, clock, labelPos, mid)
t = Stateflow.Transition(ch);
t.Source = a; t.Destination = b;
t.SourceOClock = clock(1); t.DestinationOClock = clock(2);
t.Tag = num2str(order);   % 番号は、全部描いたあとに付ける
t.FontSize = 14; t.LabelString = label;
% 自分に戻る矢印は、線を状態の外側に出す。内側を通ると「内部遷移」になり、
% ほかの矢印のあとに調べられて、要求の優先が崩れる
if nargin > 7, t.MidPoint = mid; end
p = t.LabelPosition; t.LabelPosition = [labelPos p(3:4)];   % 状態や、ほかの文字と重ねない
end

function name_lines(model, varargin)
% 出力の信号に名前を付ける（記録したデータを、順番ではなく名前で取り出すため）
for k = 1:numel(varargin)
    h = get_param([model '/' varargin{k}], 'LineHandles');
    set_param(h.Inport, 'Name', varargin{k});
end
end
