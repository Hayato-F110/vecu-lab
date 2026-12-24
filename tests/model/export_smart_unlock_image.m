function export_smart_unlock_image(outPng)
% Chart（4つの状態の図）を PNG に書き出す。全体のブロック図も、隣に書き出す。
here = fileparts(mfilename('fullpath'));
if nargin < 1, outPng = fullfile(here, 'smart_unlock_chart.png'); end
model = 'smart_unlock_model';
if ~bdIsLoaded(model)
    load_system(fullfile(here, [model '.slx']));
    closer = onCleanup(@() close_system(model, 0)); %#ok<NASGU>
end
% print にパスを渡すとブロックの外枠だけになるので、Chart の中身を sfprint で書き出す
ch = find(sfroot, '-isa','Stateflow.Chart', 'Path',[model '/SmartUnlock']);
sfprint(ch, 'png', outPng, 1);
[p, f] = fileparts(outPng);
print(['-s' model], '-dpng', '-r150', fullfile(p, [f '_top.png']));
end
