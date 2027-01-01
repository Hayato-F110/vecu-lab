/* 照らし合わせ：決まり F-1〜F-8（docs/test-plans/DTE-15.md） */
#ifndef FUZZ_CHECK_H
#define FUZZ_CHECK_H

#include "fuzz_model.h"

/* ---- fuzz_facts.c：F-8 の見張りが使う、届いた事実。模型の列とは別に持つ ---- */
void Fuzz_ResetFacts(void); /* 入力の始め */
void Fuzz_ClearFacts(void); /* 起動のとき。届いた順の番号は続ける */
void Fuzz_RecordArrival(const Judgement *judged);
void Fuzz_AssumeStopped(void);         /* 入力の始めに、車速 0 が届いたことにする */
void Fuzz_FailSpeed(uint64_t counter); /* 車速の、自分の番号の保存に失敗した */
/* 番号が counter の要求（なければ、最後に届いた要求）より先に届いた、最新の車速が停車中か。
 * 鍵の更新では、この周期に届いた車速を数えない（SWR-036）。
 * 解錠では、あとに届いて、もう SWC に渡った車速も数える（同じ周期なら新しい車速で決める。SWR-043） */
uint8_t Fuzz_UpdateWasStopped(uint64_t counter);
uint8_t Fuzz_UnlockWasStopped(uint64_t counter);

/* ---- fuzz_check.c・fuzz_after.c ---- */
/* 模型を進める前に見る決まり */
void Fuzz_CheckBefore(Judgement judged);
/* 模型を進めたあとに見る決まり。最後に、記録を空にする */
void Fuzz_CheckAfter(void);
void Fuzz_ForgetNonces(void);

extern const Judgement Fuzz_NoFrame; /* フレーム以外の操作のとき、Fuzz_CheckBefore に渡す */

#endif
