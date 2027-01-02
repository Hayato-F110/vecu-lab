/* LockCheck.h の中身。BSW は、書けなかった指示を覚えない（SWR-044）。だから、指示が届かなかったときも、
 * 届いたのに錠が動かなかったときも、ここで気づき、今のドアと車速で出し直すかを決める */
#include "LockCheck.h"

#define NO_REASON ((UnlockDenied_t)0U) /* 解錠をやめる理由はない */
#define NOT_STARTED (0U)               /* まだ1周期も数えていない */

static LockState_t ReadLock(void);
static LockState_t KeepKnown(LockState_t lock);
static void JudgeUnknown(LockState_t lock);
static void ReportLockFault(void);
static void Try(void);
static void Watch(DoorState_t door, VehicleMotion_t motion);
static LockCheck_Result JudgeHand(LockState_t before, LockState_t lock);
static LockCheck_Result Advance(LockState_t lock);
static uint8_t HasMoved(LockState_t lock);
static void FinishCheck(void);
static LockCheck_Result RetryLock(void);
static LockCheck_Result RetryUnlock(void);

static LockState_t LastKnown; /* 最後に分かった錠の状態 */
static uint32_t StartTicks;   /* 起動してからの周期。待つ時間まで数える */
static uint8_t IsUnknown;     /* 故障の原因1：錠の状態が分からない */
static uint8_t IsStuck;       /* 故障の原因2：指示しても動かなかった */
/* 単体テストが戻せるように、ファイルの範囲に置く */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static FaultState_t LockFault; /* 最後に知らせた故障。0 の FAULTSTATE_NONE から始まる */

/* 今の指示と、その確かめ */
static uint8_t IsChecking;
static LockState_t Target;  /* 指示のとおりに動いたときの、錠の状態 */
static uint8_t HasToMove;   /* 指示の前は Target でなかった。動いたことの証拠になる */
static uint32_t CheckTicks; /* 最後に出してからの周期 */
static uint8_t MustSettle;  /* 前の指示の確かめの途中で替えた。前の指示で、錠があとから動くかもしれない */
static uint32_t Tries;      /* 出した回数 */
static uint8_t IsOneTry;    /* 施錠できなかったあと。10秒ごとに1回だけ出す */
static uint8_t HasNotMoved; /* 最後に出してから、指示と違う状態を見た。動いていない証拠になる */
static uint8_t IsDoorSafe;  /* 待つ間、ドアがずっと「閉」だった */
static UnlockDenied_t DropReason; /* 待つ間に、走行中か車速が不明になった。その最初の理由 */
/* 動いたと確かめずにやめた解錠の指示がある。錠が、あとで読むかもしれない */
static uint8_t MayUnlockLate;

static LockState_t ReadLock(void)
{
    static LockState_t received;
    LockState_t lock;
    Std_ReturnType result;

    received = LOCKSTATE_UNKNOWN;
    result = Rte_Read_SmartUnlock_LockInput(&received);
    if (result == E_OK)
    {
        lock = received;
    }
    else
    {
        lock = LOCKSTATE_UNKNOWN;
    }
    received = 0U;
    return lock;
}

/* 最後に分かった錠の状態を覚え、その前の値を返す。JudgeUnknown が周期を数える前に呼ぶ */
static LockState_t KeepKnown(LockState_t lock)
{
    LockState_t before;

    if (StartTicks == NOT_STARTED)
    {
        /* 起動して最初の周期。電源を入れたときの 0（施錠）を、分かった値としない */
        LastKnown = LOCKSTATE_UNKNOWN;
    }
    else
    {
        /* 2周期目から */
    }
    before = LastKnown;
    if (lock != LOCKSTATE_UNKNOWN)
    {
        LastKnown = lock;
    }
    else
    {
        /* 最後に分かった値を残す。分かるようになったときに、変わったかを見るため */
    }
    return before;
}

/* 起動の直後は、決めた時間まで、届かなくても故障としない（SWR-052） */
static void JudgeUnknown(LockState_t lock)
{
    if (StartTicks < SMARTUNLOCK_STEP_LOCK_START_WAIT_COUNT)
    {
        StartTicks++;
    }
    else
    {
        /* 待つ時間は過ぎた。数え続けると、0 に戻ってしまう */
    }
    IsUnknown = FALSE;
    if ((lock == LOCKSTATE_UNKNOWN) && (StartTicks >= SMARTUNLOCK_STEP_LOCK_START_WAIT_COUNT))
    {
        IsUnknown = TRUE;
    }
    else
    {
        /* 分かるか、起動の直後 */
    }
}

/* 原因のどちらかがあれば故障。変わったときだけ知らせる */
static void ReportLockFault(void)
{
    FaultState_t now;

    now = FAULTSTATE_NONE;
    if ((IsUnknown == TRUE) || (IsStuck == TRUE))
    {
        now = FAULTSTATE_ACTIVE;
    }
    else
    {
        /* どちらの原因もない */
    }
    if (now != LockFault)
    {
        LockFault = now;
        (void)Rte_Write_SmartUnlock_LockFault(now); /* 決まった値だけを書くので、断られない */
    }
    else
    {
        /* 前と同じ */
    }
}

/* 指示を1回出し、確かめの時間を始めから数える */
static void Try(void)
{
    LockCommand_t command;

    command = LOCKCOMMAND_UNLOCK;
    if (Target == LOCKSTATE_LOCKED)
    {
        command = LOCKCOMMAND_LOCK;
    }
    else
    {
        /* 解錠 */
    }
    (void)Rte_Write_SmartUnlock_LockOutput(command); /* 書けなくても分からない。錠の状態で確かめる */
    if (Tries < SMARTUNLOCK_LOCK_TRIES)
    {
        Tries++;
    }
    else
    {
        /* 呼ぶ側が、上限より小さいことを確かめた。ここには来ない */
    }
    CheckTicks = 0U;
    HasNotMoved = FALSE;
}

void LockCheck_Order(LockCommand_t command)
{
    Target = LOCKSTATE_LOCKED;
    if (command == LOCKCOMMAND_UNLOCK)
    {
        Target = LOCKSTATE_UNLOCKED;
        IsOneTry = FALSE; /* 新しい要求。次の施錠も、1回目からやり直す */
    }
    else
    {
        /* 施錠 */
    }
    HasToMove = FALSE;
    if (LastKnown != Target)
    {
        HasToMove = TRUE;
    }
    else
    {
        /* もう指示のとおりになっている。そのままでも、直った証拠にはならない */
    }
    IsChecking = TRUE;
    IsDoorSafe = TRUE;
    DropReason = NO_REASON;
    Tries = 0U;
    Try();
}

void LockCheck_Cancel(void)
{
    MustSettle = IsChecking;
    IsChecking = FALSE;
}

/* 出し直してよいかを、待つ間の毎周期で見る。1周期だけの変化も見落とさない */
static void Watch(DoorState_t door, VehicleMotion_t motion)
{
    if (door != DOORSTATE_CLOSED)
    {
        IsDoorSafe = FALSE;
    }
    else
    {
        /* 閉まっている */
    }
    if ((motion == VEHICLEMOTION_STOPPED) || (DropReason != NO_REASON))
    {
        /* 停車中か、もう理由がある */
    }
    else if (motion == VEHICLEMOTION_MOVING)
    {
        DropReason = UNLOCKDENIED_MOVING;
    }
    else
    {
        DropReason = UNLOCKDENIED_SPEED_UNKNOWN;
    }
}

/* 指示を待っていないのに、錠の状態が変わった。中の人が手で動かした（SWR-054）。
 * やめた解錠の指示が残っているときだけは、それが読まれたとみなす。手で開けたとみなすと、開いたまま残る */
static LockCheck_Result JudgeHand(LockState_t before, LockState_t lock)
{
    LockCheck_Result result;

    result = LOCKRESULT_NONE;
    if ((before == LOCKSTATE_LOCKED) && (lock == LOCKSTATE_UNLOCKED))
    {
        result = LOCKRESULT_HAND_UNLOCKED;
        if (MayUnlockLate == TRUE)
        {
            result = LOCKRESULT_LATE_UNLOCKED;
        }
        else
        {
            /* 手で開けた */
        }
        MayUnlockLate = FALSE;
    }
    else if ((before == LOCKSTATE_UNLOCKED) && (lock == LOCKSTATE_LOCKED))
    {
        result = LOCKRESULT_HAND_LOCKED;
    }
    else
    {
        /* 変わっていないか、前か今が分からない */
    }
    return result;
}

static LockCheck_Result RetryLock(void)
{
    LockCheck_Result result;

    result = LOCKRESULT_NONE;
    if (IsDoorSafe == FALSE)
    {
        IsChecking = FALSE;
        result = LOCKRESULT_UNSAFE_TO_LOCK;
    }
    else if ((Tries < SMARTUNLOCK_LOCK_TRIES) && (IsOneTry == FALSE))
    {
        Try();
    }
    else
    {
        IsChecking = FALSE;
        if (HasNotMoved == TRUE)
        {
            IsStuck = TRUE;
            IsOneTry = TRUE;
            result = LOCKRESULT_NOT_LOCKED;
        }
        else
        {
            /* センサーだけが壊れているかもしれない。動いたとみなす */
        }
    }
    return result;
}

static LockCheck_Result RetryUnlock(void)
{
    LockCheck_Result result;

    result = LOCKRESULT_NONE;
    if (DropReason != NO_REASON)
    {
        IsChecking = FALSE;
        MayUnlockLate = TRUE;
        (void)Rte_Send_SmartUnlock_UnlockDenied(DropReason); /* 決まった値だけを書くので、断られない */
    }
    else if (Tries < SMARTUNLOCK_LOCK_TRIES)
    {
        Try();
        result = LOCKRESULT_UNLOCK_REPEATED;
    }
    else
    {
        IsChecking = FALSE;
        MayUnlockLate = TRUE;
        if (HasNotMoved == TRUE)
        {
            IsStuck = TRUE;
            (void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_LOCK_STUCK); /* 上と同じ */
        }
        else
        {
            /* センサーだけが壊れているかもしれない。動いたとみなす */
        }
    }
    return result;
}

/* 指示のとおりになっていない周期に、確かめを進める。時間になったら、出し直すか、やめるかを決める */
static LockCheck_Result Advance(LockState_t lock)
{
    LockCheck_Result result;

    result = LOCKRESULT_NONE;
    if (CheckTicks < SMARTUNLOCK_STEP_LOCK_CHECK_COUNT)
    {
        CheckTicks++;
    }
    else
    {
        /* 下で 0 に戻すか、確かめを終えるので、ここには来ない */
    }
    if ((lock != LOCKSTATE_UNKNOWN) && (lock != Target))
    {
        HasNotMoved = TRUE; /* このあと一瞬だけ分からなくなっても、動いたとみなさない */
    }
    else
    {
        /* 分からないか、前の指示で動くのを待っている */
    }
    if (CheckTicks < SMARTUNLOCK_STEP_LOCK_CHECK_COUNT)
    {
        /* まだ待つ */
    }
    else if (Target == LOCKSTATE_LOCKED)
    {
        MustSettle = FALSE; /* 前の指示で動く時間は過ぎた */
        result = RetryLock();
    }
    else
    {
        MustSettle = FALSE; /* 上と同じ */
        result = RetryUnlock();
    }
    return result;
}

/* 指示のとおりに動いたとみなせるか。前の指示を替えたときは、300 ms の終わりの状態で決める。
 * 動く前の状態が、たまたま今の指示と同じなことがあるため */
static uint8_t HasMoved(LockState_t lock)
{
    uint8_t moved;
    uint8_t settled;
    uint32_t elapsed; /* この周期まで */

    moved = FALSE;
    elapsed = CheckTicks + 1U;
    settled = TRUE;
    if ((MustSettle == TRUE) && (elapsed < SMARTUNLOCK_STEP_LOCK_CHECK_COUNT))
    {
        settled = FALSE;
    }
    else
    {
        /* 前の指示では、もう動かない */
    }
    if ((lock == Target) && (settled == TRUE))
    {
        moved = TRUE;
    }
    else
    {
        /* まだ動いていないか、前の指示で動くかもしれない */
    }
    return moved;
}

/* 1回でも指示のとおりになれば終わり。このあとの変化は、手で動かしたもの */
static void FinishCheck(void)
{
    IsChecking = FALSE;
    MustSettle = FALSE;
    if (HasToMove == TRUE)
    {
        IsStuck = FALSE;
        MayUnlockLate = FALSE; /* 錠は指示を順に読む。前の指示は、もう残っていない */
    }
    else
    {
        /* 動いたとは言えない。故障を残す */
    }
}

LockCheck_Result LockCheck_Judge(DoorState_t door, VehicleMotion_t motion)
{
    LockCheck_Result result;
    LockState_t lock;
    LockState_t before;
    uint8_t moved;

    result = LOCKRESULT_NONE;
    lock = ReadLock();
    before = KeepKnown(lock);
    JudgeUnknown(lock);
    moved = HasMoved(lock);
    if (IsChecking == FALSE)
    {
        result = JudgeHand(before, lock);
    }
    else if (moved == TRUE)
    {
        FinishCheck();
    }
    else
    {
        Watch(door, motion);
        result = Advance(lock);
    }
    ReportLockFault();
    return result;
}
