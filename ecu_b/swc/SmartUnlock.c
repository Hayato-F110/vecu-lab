/* スマートアンロックの SWC。状態の表と要求は docs/standard/02-requirements.md。
 * 届く要求は、BSW が復号・認証・再送の検知を済ませたものだけ。この SWC は暗号も鍵も知らない。
 * 錠への指示と、動いたかの確かめは LockCheck.c。ここでは、その結果で状態を変える */
#include "Rte.h"

#include "LockCheck.h"

typedef enum
{
    STATE_INIT = 0, /* 起動の直後。ドアが閉まっていると分かるまで、錠を動かさない */
    STATE_LOCKED,   /* 施錠 */
    STATE_WAITING,  /* 解錠し、ドアが開くのを待っている（10秒を数えている） */
    STATE_HOLD      /* 解錠のまま。ドアが開いたか、開閉が分からない。自動では施錠しない */
} State;

static void Unlock(DoorState_t door);
static void ReportFault(DoorState_t door);
static void Wait(DoorState_t door);
static VehicleMotion_t ToMotion(VehicleSpeed_t speed);
static uint8_t IsUnlockAllowed(VehicleMotion_t motion);
static void ChangeState(DoorState_t door, uint8_t requested);
static void FollowHand(LockCheck_Result result, State before);
static void FollowLock(LockCheck_Result result, State before);
static void UpdateLock(DoorState_t door, VehicleMotion_t motion, uint8_t requested);
static DoorState_t ReadDoor(void);
static FaultState_t JudgeArrival(Std_ReturnType result);
static void ReportSpeedLost(Std_ReturnType result);
static VehicleSpeed_t ReadSpeed(void);

static State Current; /* 0 の STATE_INIT から始まる */
static uint32_t ElapsedTicks;
/* 単体テストが戻せるように、ファイルの範囲に置く */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static FaultState_t Fault; /* 0 の FAULTSTATE_NONE から始まる */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static FaultState_t SpeedLost; /* 0 の FAULTSTATE_NONE から始まる */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static uint32_t SpeedWaitedCount; /* 起動してから、車速が一度も届いていない間に呼ばれた回数 */

static void Unlock(DoorState_t door)
{
    LockCheck_Order(LOCKCOMMAND_UNLOCK);
    ElapsedTicks = 0U;
    if (door == DOORSTATE_OPEN)
    {
        Current = STATE_HOLD;
    }
    else
    {
        Current = STATE_WAITING;
    }
}

static void ReportFault(DoorState_t door)
{
    FaultState_t now;

    now = FAULTSTATE_NONE;
    if (door == DOORSTATE_UNKNOWN)
    {
        now = FAULTSTATE_ACTIVE;
    }
    else
    {
        /* 開閉が分かる */
    }
    if (now != Fault)
    {
        Fault = now;
        (void)Rte_Write_SmartUnlock_DoorFault(now); /* 決まった値だけを書くので、断られない */
    }
    else
    {
        /* 前と同じ。変わったときだけ知らせる */
    }
}

static void Wait(DoorState_t door)
{
    if (ElapsedTicks < SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT)
    {
        ElapsedTicks++;
    }
    else
    {
        /* 起きない。10秒たった周期で、待つのをやめる */
    }
    if (door == DOORSTATE_OPEN)
    {
        /* 10秒ちょうどに開いたときも、開いた方を先に見るので施錠しない（SWR-004） */
        Current = STATE_HOLD;
    }
    else if (ElapsedTicks >= SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT)
    {
        if (door == DOORSTATE_CLOSED)
        {
            LockCheck_Order(LOCKCOMMAND_LOCK);
            Current = STATE_LOCKED;
        }
        else
        {
            /* 開いているかもしれないドアは施錠しない（SWR-006） */
            Current = STATE_HOLD;
        }
    }
    else
    {
        /* 10秒たっていない。待ち続ける */
    }
}

/* 車速から車の状態を決める。解錠と、BSW への知らせ（SWR-036）が、同じ決め方を使う。
 * ecu_a の SpeedSender_ReportMotion も同じ決め方。別の ECU の SWC なので、部品を共用しない。
 * 決め方を変えるときは、両方を直す */
static VehicleMotion_t ToMotion(VehicleSpeed_t speed)
{
    VehicleMotion_t motion;

    motion = VEHICLEMOTION_STOPPED;
    if (speed == VEHICLESPEED_UNKNOWN)
    {
        motion = VEHICLEMOTION_UNKNOWN;
    }
    else if (speed >= SMARTUNLOCK_MOVING_SPEED_KMH)
    {
        motion = VEHICLEMOTION_MOVING;
    }
    else
    {
        /* 停車中 */
    }
    return motion;
}

/* 走行中・車速が分からないときは、解錠の要求を断る（SWR-043）。断るたびに理由を出す */
static uint8_t IsUnlockAllowed(VehicleMotion_t motion)
{
    uint8_t allowed;

    allowed = FALSE;
    if (motion == VEHICLEMOTION_UNKNOWN)
    {
        /* 決まった値だけを書くので、断られない */
        (void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_SPEED_UNKNOWN);
    }
    else if (motion == VEHICLEMOTION_MOVING)
    {
        /* 決まった値だけを書くので、断られない */
        (void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_MOVING);
    }
    else
    {
        allowed = TRUE;
    }
    return allowed;
}

/* ドアの状態と、通してよい要求から、錠と状態を変える */
static void ChangeState(DoorState_t door, uint8_t requested)
{
    uint8_t isFirstClosed;

    if ((Current == STATE_INIT) && (door == DOORSTATE_CLOSED))
    {
        isFirstClosed = TRUE;
    }
    else
    {
        isFirstClosed = FALSE;
    }
    if (requested == TRUE)
    {
        Unlock(door);
    }
    else if (isFirstClosed == TRUE)
    {
        /* 開いている・分からないドアは、起動のときも施錠しない（SWR-002） */
        LockCheck_Order(LOCKCOMMAND_LOCK);
        Current = STATE_LOCKED;
    }
    else if (Current == STATE_WAITING)
    {
        Wait(door);
    }
    else
    {
        /* 施錠・解錠のまま・起動の直後：ここでは変えない */
    }
}

/* 手で動かした錠に、状態を合わせる（SWR-054）。
 * before は、この周期の始めの状態。この周期に施錠を指示したなら、手で開けた結果で上書きしない */
static void FollowHand(LockCheck_Result result, State before)
{
    if ((result == LOCKRESULT_HAND_UNLOCKED) && (before == STATE_LOCKED))
    {
        Current = STATE_HOLD; /* 中の人が開けた錠を、自動で閉め直さない */
    }
    else if ((result == LOCKRESULT_HAND_LOCKED) && (Current != STATE_INIT))
    {
        Current = STATE_LOCKED;
    }
    else
    {
        /* 手で動かしていないか、変えない状態。「待ち」で開いたのは、やめた解錠の指示があとで読まれたのかもしれない。
         * 起動の直後は、ドアが閉まったら、いつもどおり施錠する（SWR-002） */
    }
}

/* 錠について分かったことから、状態を変える（SWR-053）。指示は出さない */
static void FollowLock(LockCheck_Result result, State before)
{
    switch (result)
    {
        case LOCKRESULT_UNSAFE_TO_LOCK:
            Current = STATE_HOLD;
            break;
        case LOCKRESULT_NOT_LOCKED:
            /* 最後に出した周期から10秒で、もう一度出す */
            Current = STATE_WAITING;
            ElapsedTicks = SMARTUNLOCK_STEP_LOCK_CHECK_COUNT;
            break;
        case LOCKRESULT_UNLOCK_REPEATED:
            /* 状態は決め直さない。「解錠のまま」を「待ち」に戻すと、閉めたドアを施錠してしまう（SWR-004） */
            ElapsedTicks = 0U;
            break;
        case LOCKRESULT_LATE_UNLOCKED:
            if (before == STATE_LOCKED)
            {
                /* 要求のない解錠なので、もう一度施錠する。10秒は、ここから数える */
                Current = STATE_WAITING;
                ElapsedTicks = 0U;
            }
            else
            {
                /* 「待ち」は、数えている10秒で施錠する。「解錠のまま」は、施錠しない */
            }
            break;
        case LOCKRESULT_HAND_UNLOCKED:
        case LOCKRESULT_HAND_LOCKED:
            FollowHand(result, before);
            break;
        case LOCKRESULT_NONE:
        default:
            /* 変わりない */
            break;
    }
}

/* 錠の確かめを1周期進め、状態を決める。requested は、通った解錠の要求があるか */
static void UpdateLock(DoorState_t door, VehicleMotion_t motion, uint8_t requested)
{
    LockCheck_Result result;
    State before;

    if (requested == TRUE)
    {
        LockCheck_Cancel(); /* 前の指示を、この周期に出し直させない */
    }
    else
    {
        /* 前の指示の確かめを続ける */
    }
    result = LockCheck_Judge(door, motion);
    before = Current;
    ChangeState(door, requested);
    if (requested == FALSE)
    {
        FollowLock(result, before); /* 上で数えた10秒を、ここで数え直す */
    }
    else
    {
        /* 新しい要求で決めた状態を、前の結果で上書きしない */
    }
}

static DoorState_t ReadDoor(void)
{
    static DoorState_t received;
    DoorState_t door;
    Std_ReturnType result;

    received = DOORSTATE_UNKNOWN;
    result = Rte_Read_SmartUnlock_DoorInput(&received);
    if (result == E_OK)
    {
        door = received;
    }
    else
    {
        door = DOORSTATE_UNKNOWN;
    }
    received = 0U;
    return door;
}

/* 読んだときの戻り値から、届いていないかを決める。起動の直後は、決めた時間まで待つ。
 * 数え方は、ecu_a の SpeedSender.c の JudgeArrival と同じにする。変えるときは、両方を直す */
static FaultState_t JudgeArrival(Std_ReturnType result)
{
    FaultState_t now;

    now = FAULTSTATE_NONE;
    if (result == RTE_E_MAX_AGE_EXCEEDED)
    {
        now = FAULTSTATE_ACTIVE;
    }
    else if (result == RTE_E_NEVER_RECEIVED)
    {
        if (SpeedWaitedCount < SMARTUNLOCK_STEP_SPEED_START_WAIT_COUNT)
        {
            SpeedWaitedCount++;
        }
        else
        {
            /* 待つ時間は過ぎた。数え続けると、0 に戻ってしまう */
        }
        if (SpeedWaitedCount >= SMARTUNLOCK_STEP_SPEED_START_WAIT_COUNT)
        {
            now = FAULTSTATE_ACTIVE;
        }
        else
        {
            /* 起動の直後。まだ待つ */
        }
    }
    else
    {
        /* 届いている */
    }
    return now;
}

/* 車速が届かないことを、変わったときだけ知らせる（SWR-051）。疑うのは、ecu_a か CAN の線。 */
static void ReportSpeedLost(Std_ReturnType result)
{
    FaultState_t now;

    now = JudgeArrival(result);
    if (now != SpeedLost)
    {
        SpeedLost = now;
        (void)Rte_Write_SmartUnlock_SpeedLostFault(now); /* 決まった値だけを書くので、断られない */
    }
    else
    {
        /* 前と同じ */
    }
}

/* 要求がなくても毎周期読む（SWR-042）。
 * RTE は、読まれたときに期限を見て、古い値を「分からない」に変える */
static VehicleSpeed_t ReadSpeed(void)
{
    static VehicleSpeed_t received;
    VehicleSpeed_t speed;
    Std_ReturnType result;

    received = VEHICLESPEED_UNKNOWN;
    result = Rte_Read_SmartUnlock_VehicleSpeed(&received);
    ReportSpeedLost(result);
    if (result == E_OK)
    {
        speed = received;
    }
    else
    {
        speed = VEHICLESPEED_UNKNOWN;
    }
    received = 0U;
    return speed;
}

void SmartUnlock_Step(void)
{
    static KeyRequest_t request;
    DoorState_t door;
    VehicleSpeed_t speed;
    VehicleMotion_t motion;
    Std_ReturnType received;
    uint8_t requested;

    request = KEYREQUEST_NONE;
    door = ReadDoor();
    ReportFault(door);
    speed = ReadSpeed();
    motion = ToMotion(speed);
    (void)Rte_Write_SmartUnlock_VehicleMotion(motion); /* 失敗しない。BSW が値を確かめる */
    received = Rte_Receive_SmartUnlock_UnlockRequest(&request);
    if ((received == E_OK) && (request == KEYREQUEST_UNLOCK))
    {
        /* 断った要求は、要求がないのと同じ。この周期のほかの処理（再施錠など）は、いつもどおり行う */
        requested = IsUnlockAllowed(motion);
    }
    else
    {
        requested = FALSE;
        /* 要求がない。断る理由も出さない */
    }

    UpdateLock(door, motion, requested);
    request = KEYREQUEST_NONE;
}
