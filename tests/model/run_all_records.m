function run_all_records(folder)
% folder の入力の CSV を全部モデルに流し、同じ名前の .out.csv を書く（tests/model/records.py の前後で使う）。
% 続けて、通った状態と矢印の割合（Simulink Coverage）を coverage.txt に書く
arguments
    folder (1,1) string
end
model = 'smart_unlock_model';
here = fileparts(mfilename('fullpath'));
% 古いモデルの出力を残さないよう、毎回作り直す。使ったスクリプトも、出力と一緒に残す（records.py が確かめる）
build_smart_unlock_model();
copyfile(fullfile(here, 'build_smart_unlock_model.m'), folder);
copyfile(fullfile(here, 'run_smart_unlock_model.m'), folder);
load_system(fullfile(here, [model '.slx']));
closer = onCleanup(@() close_system(model, 0)); %#ok<NASGU>
set_param(model, 'CovEnable','on', 'CovScope','EntireSystem', 'CovMetricStructuralLevel','MCDC', ...
    'CovSaveSingleToWorkspaceVar','on', 'CovSaveName','covdata', 'CovHtmlReporting','off');
files = dir(fullfile(folder, '*.csv'));
files = files(~endsWith({files.name}, '.out.csv'));
total = [];
for k = 1:numel(files)
    in = fullfile(folder, files(k).name);
    cov = run_smart_unlock_model(in, replace(in, '.csv', '.out.csv'));
    if isempty(total), total = cov; else, total = total + cov; end
end
fid = fopen(fullfile(folder, 'coverage.txt'), 'w', 'n', 'UTF-8');
c = onCleanup(@() fclose(fid));
chart = [model '/SmartUnlock'];
for target = {model, chart}
    d = decisioninfo(total, target{1}); n = conditioninfo(total, target{1}); m = mcdcinfo(total, target{1});
    fprintf(fid, '%s 分岐 %d/%d 条件 %d/%d MCDC %d/%d\n', target{1}, d, n, m);
end
% 通っていない条件の内訳
cvhtml(fullfile(folder, 'coverage.html'), total, '-sRT=0');
fprintf('入力 %d 個を流した\n', numel(files));
end
