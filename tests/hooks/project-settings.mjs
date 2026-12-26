// Hook のテストが使う、このプロジェクトの Jira の番号。Hook と同じ .claude/hooks/project.json から読む
import { readFileSync } from "node:fs";

const PROJECT = JSON.parse(readFileSync(new URL("../../.claude/hooks/project.json", import.meta.url), "utf8"));

export const DONE = PROJECT.doneTransitionIds[0];
export const FIELDS = PROJECT.jiraFields;
