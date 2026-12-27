function mutate_smart_unlock_model()
% モデルを1か所ずつわざと壊し、test_smart_unlock_model が落ちるかを見る（テストの弱さの確かめ）。
% メモリの上だけで壊し、ファイルには保存しない。先に build_smart_unlock_model でモデルを作っておく。
% 「ドアが開を10秒のあとに見る」だけは落ちない。10秒でドアが開なら、先に見る矢印も同じ状態へ同じ出力で移り、
% 動きが変わらないため（テストの抜けではない）。ほかの壊し方は、すべて落ちるのが正しい。
model = 'smart_unlock_model';
m = { ...
 '10秒を1周期長くする',       @() set_param([model '/TimeoutCycles'],'Value','uint32(round(10/Ts))+uint32(1)')
 '10秒を1周期短くする',       @() set_param([model '/TimeoutCycles'],'Value','uint32(round(10/Ts))-uint32(1)')
 '10秒を1000周期に固定する',  @() set_param([model '/TimeoutCycles'],'Value','uint32(1000)')
 '最初の周期の処理をやめる',  @() chartset(model)
 '走行の境目を 6 km/h にする', @() set_param([model '/InputJudge/ReasonByLimit'],'Threshold','6')
 '断らずに解錠する',          @() set_param([model '/InputJudge/NoReason'],'relop','>=')
 '待ちの再要求の矢印を消す',  @() drop(model,'Wait','Wait',1)
 '待ちの要求を10秒のあとに見る', @() order(model,'Wait','Wait',1,5)
 'ドアが開を10秒のあとに見る', @() order(model,'Wait','Hold',3,5)
 '10秒で不明の矢印を消す',    @() drop(model,'Wait','Hold',5)
 '施錠からドアが開の要求を消す', @() drop(model,'Locked','Hold',2)
 '10秒の施錠でドアを見ない',  @() label(model,'Wait','Locked',4,'[after(timeout, tick)]{lock = LOCK;}')};
caught = 0;
for i = 1:size(m,1)
    load_system(model); m{i,2}(); msg = '';
    try, evalc('test_smart_unlock_model'); catch e, msg = e.message; end
    close_system(model,0);
    hit = strcmp(msg,'期待と違う場合がある');   % 動かないだけのエラーは、見つけたことに数えない
    caught = caught + hit;
    fprintf('%s：%s %s\n', m{i,1}, string(hit).replace(["true","false"],["落ちた","落ちない"]), msg);
end
fprintf('壊し方 %d 件のうち、落ちた %d 件\n', size(m,1), caught);
end
function chartset(model)
c = find(sfroot,'-isa','Stateflow.Chart','Path',[model '/SmartUnlock']); c.ExecuteAtInitialization = false;
end
function t = arrow(model,a,b,tag)
c = find(sfroot,'-isa','Stateflow.Chart','Path',[model '/SmartUnlock']); t = [];
for x = find(c,'-isa','Stateflow.Transition')'
    if ~isempty(x.Source) && strcmp(x.Source.Name,a) && strcmp(x.Destination.Name,b) && strcmp(x.Tag,num2str(tag)), t = x; end
end
assert(~isempty(t),'矢印が見つからない');
end
function drop(model,a,b,tag), delete(arrow(model,a,b,tag)); end
function order(model,a,b,tag,n), t = arrow(model,a,b,tag); t.ExecutionOrder = n; assert(t.ExecutionOrder==n); end
function label(model,a,b,tag,s), t = arrow(model,a,b,tag); t.LabelString = s; end
