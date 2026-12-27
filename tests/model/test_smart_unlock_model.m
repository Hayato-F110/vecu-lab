function test_smart_unlock_model()
% 要求から先に決めた期待の値と、モデルの出力を比べる。先に build_smart_unlock_model でモデルを作っておく。
% 期待の値は、モデルの出力を見て直さない。食い違ったら、要求に戻って原因を調べる。
%
% 書き方：1行 = 同じ値が続く区間 [周期の数, 値...]
%   in  = [周期の数, request, door, speed]
%   out = [周期の数, lock, fault, deny, motion, state]
% 数え方：解錠した周期を 0 とし、10秒 / 周期 の番号の周期に施錠する（10 ms なら 1000）。
here = fileparts(mfilename('fullpath'));
cases = make_cases();
outdir = tempname(here);   % 毎回新しいフォルダに書く（前の結果を消さない）
mkdir(outdir);
ng = 0;
for i = 1:numel(cases)
    c = cases(i);
    in = expand(c.in);  want = expand(c.out);
    assert(size(in,1) == size(want,1), '%s：入力と期待の行数が違う', c.name);
    fin = fullfile(outdir, sprintf('case%02d_in.csv', i));
    fout = fullfile(outdir, sprintf('case%02d_out.csv', i));
    write_csv(fin, 'request,door,speed', in);
    if isempty(c.ts)
        run_smart_unlock_model(fin, fout);         % 周期を省いた呼び方も確かめる
    else
        run_smart_unlock_model(fin, fout, c.ts);
    end
    ng = ng + judge(c.name, fout, want);
end
ng = ng + test_random(outdir);
ng = ng + test_rejects(outdir);
total = numel(cases) + 2 + 5;   % 表の場合 ＋ 乱数2件 ＋ 断る入力5件
fprintf('結果：%d 件のうち OK %d、NG %d\n', total, total-ng, ng);
assert(ng == 0, '期待と違う場合がある');
end

function cs = make_cases()
cs = struct('name',{},'ts',{},'in',{},'out',{});
    function add(name, ts, in, out)
        cs(end+1) = struct('name',name,'ts',ts,'in',in,'out',out);
    end
% --- 起動のとき（SWR-002、SWR-006）
add('起動：最初の周期からドアが閉 → その周期に施錠', [], [3 0 1 0], [3 1 0 0 1 1]);
add('起動：ドアが開 → 待つ → 閉で施錠', [], [5 0 2 0; 2 0 1 0], [5 0 0 0 1 0; 2 1 0 0 1 1]);
add('起動：ドアが不明 → 待って故障 → 閉で施錠', [], [5 0 0 0; 2 0 1 0], [5 0 1 0 1 0; 2 1 0 0 1 1]);
add('起動：10秒をこえて開のままでも動かない', [], [1005 0 2 0], [1005 0 0 0 1 0]);
add('起動：10秒をこえて不明のままでも動かない', [], [1005 0 0 0], [1005 0 1 0 1 0]);
add('起動と同じ周期に要求（閉）：要求が優先', [], [1 1 1 0; 1 0 1 0], [2 2 0 0 1 2]);
add('起動と同じ周期に要求（開）：解錠のまま', [], [1 1 2 0; 3 0 1 0], [4 2 0 0 1 3]);
add('起動と同じ周期に要求（不明）：待ち', [], [1 1 0 0; 2 0 0 0], [3 2 1 0 1 2]);
add('起動で断った要求（閉）：起動の施錠はする', [], [1 1 1 5; 1 0 1 0], [1 1 0 1 2 1; 1 1 0 0 1 1]);
add('起動で断った要求（不明・開）：動かない', [], [1 1 0 254; 1 1 2 254; 1 0 2 0], [1 0 1 2 0 0; 1 0 0 2 0 0; 1 0 0 0 1 0]);
% --- 10秒ちょうどと前後（SWR-003）
add('1000 周期ちょうどで施錠（999 では待ち）', [], [1 0 1 0; 1 1 1 0; 999 0 1 0; 2 0 1 0], ...
    [1 1 0 0 1 1; 1000 2 0 0 1 2; 2 1 0 0 1 1]);
add('10秒の間に不明になっても、10秒に閉なら施錠', [], [1 1 1 0; 500 0 0 0; 499 0 1 0; 1 0 1 0], ...
    [1 2 0 0 1 2; 500 2 1 0 1 2; 499 2 0 0 1 2; 1 1 0 0 1 1]);
% --- ドアが開（SWR-004）
add('待ちの間に開 → 解錠のまま。閉めても施錠しない', [], [1 1 1 0; 10 0 1 0; 1 0 2 0; 1100 0 1 0], ...
    [11 2 0 0 1 2; 1101 2 0 0 1 3]);
add('999 周期で開 → 解錠のまま', [], [1 1 1 0; 998 0 1 0; 1 0 2 0; 3 0 1 0], [999 2 0 0 1 2; 4 2 0 0 1 3]);
add('1000 周期ちょうどで開 → 解錠のまま', [], [1 1 1 0; 999 0 1 0; 1 0 2 0; 3 0 1 0], [1000 2 0 0 1 2; 4 2 0 0 1 3]);
add('1001 周期で開 → もう施錠ずみのまま', [], [1 1 1 0; 1000 0 1 0; 2 0 2 0], [1000 2 0 0 1 2; 3 1 0 0 1 1]);
% --- 10秒でドアが不明（SWR-006）
add('10秒で不明 → 施錠しない。あとで閉でも施錠しない', [], [1 1 1 0; 999 0 1 0; 1 0 0 0; 1100 0 1 0], ...
    [1000 2 0 0 1 2; 1 2 1 0 1 3; 1100 2 0 0 1 3]);
% --- もう一度の要求（SWR-005）
add('500 周期で要求 → そこから 1000 周期', [], [1 1 1 0; 499 0 1 0; 1 1 1 0; 999 0 1 0; 1 0 1 0], ...
    [1500 2 0 0 1 2; 1 1 0 0 1 1]);
add('1000 周期ちょうどで要求（閉）→ 要求が優先、数え直し', [], [1 1 1 0; 999 0 1 0; 1 1 1 0; 999 0 1 0; 1 0 1 0], ...
    [2000 2 0 0 1 2; 1 1 0 0 1 1]);
add('1000 周期ちょうどで要求（不明）→ 数え直し、次の10秒に閉で施錠', [], [1 1 1 0; 999 0 1 0; 1 1 0 0; 999 0 1 0; 1 0 1 0], ...
    [1000 2 0 0 1 2; 1 2 1 0 1 2; 999 2 0 0 1 2; 1 1 0 0 1 1]);
add('1000 周期ちょうどで要求（開）→ 解錠のまま', [], [1 1 1 0; 999 0 1 0; 1 1 2 0; 2 0 1 0], [1000 2 0 0 1 2; 3 2 0 0 1 3]);
add('待ちで要求とドアが開が重なる → 解錠のまま', [], [1 1 1 0; 5 0 1 0; 1 1 2 0; 1100 0 1 0], [6 2 0 0 1 2; 1101 2 0 0 1 3]);
add('要求が3周期続く → 最後の要求から数える', [], [3 1 1 0; 999 0 1 0; 1 0 1 0], [1002 2 0 0 1 2; 1 1 0 0 1 1]);
% --- 施錠・解錠のままからの要求（SWR-002、表）
add('施錠からの要求：閉・開・不明', [], [1 0 1 0; 1 1 1 0; 1000 0 1 0; 1 1 2 0; 1 0 1 0; 1 1 0 0], ...
    [1 1 0 0 1 1; 1000 2 0 0 1 2; 1 1 0 0 1 1; 2 2 0 0 1 3; 1 2 1 0 1 2]);
add('施錠のまま開・不明になっても動かない', [], [1 0 1 0; 2 0 2 0; 2 0 0 0], [3 1 0 0 1 1; 2 1 1 0 1 1]);
add('施錠からドアが開で要求 → 解錠のまま', [], [1 0 1 0; 1 1 2 0; 2 0 1 0], [1 1 0 0 1 1; 3 2 0 0 1 3]);
add('解錠のままから要求（開）は動かず、（閉）で待ち → 10秒で施錠', [], [2 1 2 0; 1 1 1 0; 999 0 1 0; 1 0 1 0], ...
    [2 2 0 0 1 3; 1000 2 0 0 1 2; 1 1 0 0 1 1]);
add('解錠のままから要求（不明）→ 待ち', [], [1 1 2 0; 1 1 0 0; 999 0 1 0; 1 0 1 0], ...
    [1 2 0 0 1 3; 1 2 1 0 1 2; 999 2 0 0 1 2; 1 1 0 0 1 1]);
% --- 断った要求（SWR-043、SYS-007）
add('車速の境目 0・4・5・250・254（要求なし）', [], [1 0 1 0; 1 0 1 4; 1 0 1 5; 1 0 1 250; 1 0 1 254], ...
    [2 1 0 0 1 1; 2 1 0 0 2 1; 1 1 0 0 0 1]);
add('施錠中：4 km/h は解錠する', [], [1 0 1 4; 1 1 1 4], [1 1 0 0 1 1; 1 2 0 0 1 2]);
add('施錠中：断る。停車しても解錠しない', [], [1 0 1 0; 1 1 1 5; 1 1 1 250; 1 1 1 254; 3 0 1 0], ...
    [1 1 0 0 1 1; 2 1 0 1 2 1; 1 1 0 2 0 1; 3 1 0 0 1 1]);
add('待ちの間に断る → 10秒を数え直さない', [], [1 1 1 0; 499 0 1 0; 1 1 1 5; 499 0 1 5; 1 0 1 5], ...
    [500 2 0 0 1 2; 1 2 0 1 2 2; 499 2 0 0 2 2; 1 1 0 0 2 1]);
add('1000 周期ちょうどで断る（閉）→ 施錠する', [], [1 1 1 0; 999 0 1 0; 1 1 1 254; 1 0 1 0], ...
    [1000 2 0 0 1 2; 1 1 0 2 0 1; 1 1 0 0 1 1]);
add('1000 周期ちょうどで断る（不明）→ 解錠のまま', [], [1 1 1 0; 999 0 1 0; 1 1 0 5; 1 0 1 0], ...
    [1000 2 0 0 1 2; 1 2 1 1 2 3; 1 2 0 0 1 3]);
add('待ちで断った周期にドアが開 → 解錠のまま', [], [1 1 1 0; 3 0 1 0; 1 1 2 5; 1 0 1 0], ...
    [4 2 0 0 1 2; 1 2 0 1 2 3; 1 2 0 0 1 3]);
add('解錠のままで断る → 変わらない', [], [1 1 2 0; 1 1 1 5; 1 1 1 254; 1 0 1 0], ...
    [1 2 0 0 1 3; 1 2 0 1 2 3; 1 2 0 2 0 3; 1 2 0 0 1 3]);
add('走行から停車になった同じ周期の要求 → 新しい車速で解錠', [], [2 0 1 50; 1 1 1 4], [2 1 0 0 2 1; 1 2 0 0 1 2]);
% --- 周期を変えても10秒（SWR-003）
for q = {0.005 2000; 0.02 500; 0.05 200; 0.1 100; 0.001 10000}'
    n = q{2};
    add(sprintf('周期 %g 秒：%d 周期で施錠', q{1}, n), q{1}, ...
        [1 1 1 0; n-1 0 1 0; 2 0 1 0], [n 2 0 0 1 2; 2 1 0 0 1 1]);
    add(sprintf('周期 %g 秒：%d 周期で開なら解錠のまま', q{1}, n), q{1}, ...
        [1 1 1 0; n-1 0 1 0; 1 0 2 0; 1 0 1 0], [n 2 0 0 1 2; 2 2 0 0 1 3]);
end
% --- 長い時間のあと（時刻の誤差で周期がずれないか）
add('20万周期のあとの要求でも、ちょうど 1000 周期', [], [200000 0 1 0; 1 1 1 0; 999 0 1 0; 2 0 1 0], ...
    [200000 1 0 0 1 1; 1000 2 0 0 1 2; 2 1 0 0 1 1]);
end

function ng = test_random(outdir)
% 乱数の長い入力で2つを見る。
%  1) 履歴によらない出力（fault・deny・motion）が、同じ行の入力から決まる値と一致する（行のずれの検出）
%  2) 全部の出力が、要求の表を1行ずつ書き写した計算と一致する
rng(21); n = 60000;
sp = [0 4 5 100 250 254];
in = [rand(n,1) < 0.002, randi([0 2],n,1), sp(randi(6,n,1))'];
in = double(in);
% ドアは毎周期変わると10秒の待ちに届かないので、長く続く区間にする
k = 1;
while k <= n
    len = randi(900); in(k:min(n,k+len),2) = randi([0 2]); k = k + len + 1;
end
fin = fullfile(outdir,'random_in.csv'); fout = fullfile(outdir,'random_out.csv');
write_csv(fin,'request,door,speed',in);
run_smart_unlock_model(fin,fout);
got = readmatrix(fout);
motion = ones(n,1); motion(in(:,3) >= 5) = 2; motion(in(:,3) == 254) = 0;
deny = zeros(n,1);
deny(in(:,1)==1 & motion==2) = 1; deny(in(:,1)==1 & motion==0) = 2;
fault = double(in(:,2)==0);
ng = report('乱数6万周期：行のずれがない', isequal(got(:,2:4),[fault deny motion]));
s = 0; lock = 0; t0 = 0; want = zeros(n,2); tr = zeros(4);
for i = 1:n
    req = in(i,1)==1 && motion(i)==1; d = in(i,2); old = s;
    if req && d ~= 2,                     s = 2; lock = 2; t0 = i;
    elseif req,                           s = 3; lock = 2;
    elseif s == 0 && d == 1,              s = 1; lock = 1;
    elseif s == 2 && d == 2,              s = 3;
    elseif s == 2 && i-t0 == 1000 && d==1, s = 1; lock = 1;
    elseif s == 2 && i-t0 == 1000,        s = 3;
    end
    tr(old+1,s+1) = tr(old+1,s+1) + (old ~= s);
    want(i,:) = [lock s];
end
fprintf('  乱数で通った状態の移り（行=前、列=次。起動・施錠・待ち・解錠のまま）：%s\n', mat2str(tr));
ng = ng + report('乱数6万周期：表の書き写しと一致', isequal(got(:,[1 5]),want));
end

function ng = test_rejects(outdir)
% 決まりにない入力と、10秒を整数の周期で表せない周期は、動かさずにエラーにする
ng = 0;
bad = {'車速 251',[0 1 251],0.01; '要求 2',[2 1 0],0.01; 'ドア 3',[0 3 0],0.01; ...
       '周期 0.03 秒（10秒が割り切れない）',[0 1 0],0.03; '周期 0 秒',[0 1 0],0};
for i = 1:size(bad,1)
    fin = fullfile(outdir,sprintf('bad%d_in.csv',i)); fout = fullfile(outdir,sprintf('bad%d_out.csv',i));
    write_csv(fin,'request,door,speed',bad{i,2});
    id = '';
    try, run_smart_unlock_model(fin,fout,bad{i,3}); catch e, id = e.identifier; end
    ng = ng + report(['断る入力：' bad{i,1}], startsWith(id,'smartUnlock:') && ~isfile(fout));
end
end

function ng = judge(name, fout, want)
got = readmatrix(fout);
head = strtrim(string(extractBefore(string(fileread(fout)), newline)));
ok = head == "lock,fault,deny,motion,state" && isequal(got,want);
ng = report(name, ok);
if ~ok && isequal(size(got),size(want))
    r = find(any(got~=want,2),1);
    fprintf('   最初の違い：周期 %d 期待 %s 実際 %s\n', r-1, mat2str(want(r,:)), mat2str(got(r,:)));
elseif ~ok
    fprintf('   大きさ：期待 %s 実際 %s\n', mat2str(size(want)), mat2str(size(got)));
end
end

function ng = report(name, ok)
word = {'NG','OK'}; fprintf('%s %s\n', word{ok+1}, name); ng = double(~ok);
end

function m = expand(seg)
m = repelem(seg(:,2:end), seg(:,1), 1);
end

function write_csv(f, head, m)
fid = fopen(f,'w'); c = onCleanup(@() fclose(fid));
fprintf(fid,'%s\n',head); fprintf(fid,'%d,%d,%d\n',m');
end
