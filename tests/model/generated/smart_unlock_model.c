/*
 * smart_unlock_model.c
 *
 * Trial License - for use to evaluate programs for possible purchase as
 * an end-user only.
 *
 * Code generation for model "smart_unlock_model".
 *
 * Model version              : 1.1
 * Simulink Coder version : 26.2 (R2026b) 22-May-2026
 * C source code generated on : Sat Dec 26 14:47:35 2026
 *
 * Target selection: grt.tlc
 * Note: GRT includes extra infrastructure and instrumentation for prototyping
 * Embedded hardware selection: Intel->x86-64 (Linux 64)
 * Code generation objectives: Unspecified
 * Validation result: Not run
 */

#include "smart_unlock_model.h"
#include "rtwtypes.h"
#include <string.h>

/* Named constants for Chart: '<Root>/SmartUnlock' */
#define smart_unlock_model_CLOSED      ((uint8_T)1U)
#define smart_unlock_model_IN_Hold     ((uint8_T)1U)
#define smart_unlock_model_IN_Init     ((uint8_T)2U)
#define smart_unlock_model_IN_Locked   ((uint8_T)3U)
#define smart_unlock_model_IN_Wait     ((uint8_T)4U)
#define smart_unlock_model_LOCK        ((uint8_T)1U)
#define smart_unlock_model_OPEN        ((uint8_T)2U)
#define smart_unlock_model_UNLOCK      ((uint8_T)2U)

/* Block states (default storage) */
DW_smart_unlock_model_T smart_unlock_model_DW;

/* External inputs (root inport signals with default storage) */
ExtU_smart_unlock_model_T smart_unlock_model_U;

/* External outputs (root outports fed by signals with default storage) */
ExtY_smart_unlock_model_T smart_unlock_model_Y;

/* Real-time model */
static RT_MODEL_smart_unlock_model_T smart_unlock_model_M_;
RT_MODEL_smart_unlock_model_T *const smart_unlock_model_M =
  &smart_unlock_model_M_;

/* Model step function */
void smart_unlock_model_step(void)
{
  uint8_T rtb_MotionByValid;
  boolean_T Accept;
  boolean_T guard1;

  /* Switch: '<S2>/ReasonByValid' incorporates:
   *  Constant: '<S2>/REASON_NONE'
   *  Constant: '<S2>/REASON_UNKNOWN'
   *  Inport: '<Root>/speed'
   *  Switch: '<S2>/ReasonByLimit'
   */
  if (smart_unlock_model_U.speed >= smart_unlock_model_P.ReasonByValid_Threshold)
  {
    rtb_MotionByValid = smart_unlock_model_P.REASON_UNKNOWN_Value;
  } else if (smart_unlock_model_U.speed >=
             smart_unlock_model_P.ReasonByLimit_Threshold) {
    /* Switch: '<S2>/ReasonByLimit' incorporates:
     *  Constant: '<S2>/REASON_DRIVING'
     */
    rtb_MotionByValid = smart_unlock_model_P.REASON_DRIVING_Value;
  } else {
    rtb_MotionByValid = smart_unlock_model_P.REASON_NONE_Value;
  }

  /* End of Switch: '<S2>/ReasonByValid' */

  /* Logic: '<S2>/Accept' incorporates:
   *  Constant: '<S4>/Constant'
   *  Constant: '<S5>/Constant'
   *  Inport: '<Root>/request'
   *  RelationalOperator: '<S4>/Compare'
   *  RelationalOperator: '<S5>/Compare'
   */
  Accept = ((smart_unlock_model_U.request ==
             smart_unlock_model_P.Requested_const) && (rtb_MotionByValid ==
             smart_unlock_model_P.NoReason_const));

  /* Chart: '<Root>/SmartUnlock' incorporates:
   *  Inport: '<Root>/door'
   */
  if (smart_unlock_model_DW.temporalCounter_i1 < MAX_uint32_T) {
    smart_unlock_model_DW.temporalCounter_i1++;
  }

  guard1 = false;
  switch (smart_unlock_model_DW.is_c3_smart_unlock_model) {
   case smart_unlock_model_IN_Hold:
    /* Outport: '<Root>/state' */
    smart_unlock_model_Y.state = 3U;
    if (Accept && (smart_unlock_model_U.door != smart_unlock_model_OPEN)) {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      smart_unlock_model_DW.temporalCounter_i1 = 0U;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Wait;

      /* Outport: '<Root>/state' */
      smart_unlock_model_Y.state = 2U;
    } else if (Accept && (smart_unlock_model_U.door == smart_unlock_model_OPEN))
    {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Hold;
    }
    break;

   case smart_unlock_model_IN_Init:
    /* Outport: '<Root>/state' */
    smart_unlock_model_Y.state = 0U;
    if (Accept && (smart_unlock_model_U.door != smart_unlock_model_OPEN)) {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      smart_unlock_model_DW.temporalCounter_i1 = 0U;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Wait;

      /* Outport: '<Root>/state' */
      smart_unlock_model_Y.state = 2U;
    } else if (Accept && (smart_unlock_model_U.door == smart_unlock_model_OPEN))
    {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Hold;

      /* Outport: '<Root>/state' */
      smart_unlock_model_Y.state = 3U;
    } else if (smart_unlock_model_U.door == smart_unlock_model_CLOSED) {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_LOCK;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Locked;

      /* Outport: '<Root>/state' */
      smart_unlock_model_Y.state = 1U;
    }
    break;

   case smart_unlock_model_IN_Locked:
    /* Outport: '<Root>/state' */
    smart_unlock_model_Y.state = 1U;
    if (Accept && (smart_unlock_model_U.door != smart_unlock_model_OPEN)) {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      smart_unlock_model_DW.temporalCounter_i1 = 0U;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Wait;

      /* Outport: '<Root>/state' */
      smart_unlock_model_Y.state = 2U;
    } else if (Accept && (smart_unlock_model_U.door == smart_unlock_model_OPEN))
    {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Hold;

      /* Outport: '<Root>/state' */
      smart_unlock_model_Y.state = 3U;
    }
    break;

   default:
    /* Outport: '<Root>/state' */
    /* case IN_Wait: */
    smart_unlock_model_Y.state = 2U;
    if (Accept && (smart_unlock_model_U.door != smart_unlock_model_OPEN)) {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      smart_unlock_model_DW.temporalCounter_i1 = 0U;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Wait;
    } else if (Accept && (smart_unlock_model_U.door == smart_unlock_model_OPEN))
    {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_UNLOCK;
      guard1 = true;
    } else if (smart_unlock_model_U.door == smart_unlock_model_OPEN) {
      guard1 = true;
    } else if ((smart_unlock_model_DW.temporalCounter_i1 >=
                smart_unlock_model_P.TimeoutCycles_Value) &&
               (smart_unlock_model_U.door == smart_unlock_model_CLOSED)) {
      /* Outport: '<Root>/lock' */
      smart_unlock_model_Y.lock = smart_unlock_model_LOCK;
      smart_unlock_model_DW.is_c3_smart_unlock_model =
        smart_unlock_model_IN_Locked;

      /* Outport: '<Root>/state' */
      smart_unlock_model_Y.state = 1U;
    } else if (smart_unlock_model_DW.temporalCounter_i1 >=
               smart_unlock_model_P.TimeoutCycles_Value) {
      guard1 = true;
    }
    break;
  }

  if (guard1) {
    smart_unlock_model_DW.is_c3_smart_unlock_model = smart_unlock_model_IN_Hold;

    /* Outport: '<Root>/state' */
    smart_unlock_model_Y.state = 3U;
  }

  /* End of Chart: '<Root>/SmartUnlock' */

  /* Outport: '<Root>/fault' incorporates:
   *  Constant: '<S1>/Constant'
   *  Inport: '<Root>/door'
   *  RelationalOperator: '<S1>/Compare'
   */
  smart_unlock_model_Y.fault = (uint8_T)(smart_unlock_model_U.door ==
    smart_unlock_model_P.DoorUnknown_const);

  /* Switch: '<S2>/DenyIfRequested' incorporates:
   *  Inport: '<Root>/request'
   */
  if (smart_unlock_model_U.request >=
      smart_unlock_model_P.DenyIfRequested_Threshold) {
    /* Outport: '<Root>/deny' */
    smart_unlock_model_Y.deny = rtb_MotionByValid;
  } else {
    /* Outport: '<Root>/deny' incorporates:
     *  Constant: '<S2>/NO_DENY'
     */
    smart_unlock_model_Y.deny = smart_unlock_model_P.NO_DENY_Value;
  }

  /* End of Switch: '<S2>/DenyIfRequested' */

  /* Switch: '<S2>/MotionByValid' incorporates:
   *  Inport: '<Root>/speed'
   *  Switch: '<S2>/MotionByLimit'
   */
  if (smart_unlock_model_U.speed >= smart_unlock_model_P.MotionByValid_Threshold)
  {
    /* Outport: '<Root>/motion' incorporates:
     *  Constant: '<S2>/MOTION_UNKNOWN'
     */
    smart_unlock_model_Y.motion = smart_unlock_model_P.MOTION_UNKNOWN_Value;
  } else if (smart_unlock_model_U.speed >=
             smart_unlock_model_P.MotionByLimit_Threshold) {
    /* Switch: '<S2>/MotionByLimit' incorporates:
     *  Constant: '<S2>/MOTION_DRIVING'
     *  Outport: '<Root>/motion'
     */
    smart_unlock_model_Y.motion = smart_unlock_model_P.MOTION_DRIVING_Value;
  } else {
    /* Outport: '<Root>/motion' incorporates:
     *  Constant: '<S2>/MOTION_STOPPED'
     */
    smart_unlock_model_Y.motion = smart_unlock_model_P.MOTION_STOPPED_Value;
  }

  /* End of Switch: '<S2>/MotionByValid' */
}

/* Model initialize function */
void smart_unlock_model_initialize(void)
{
  /* Registration code */

  /* initialize error status */
  rtmSetErrorStatus(smart_unlock_model_M, (NULL));

  /* states (dwork) */
  (void) memset((void *)&smart_unlock_model_DW, 0,
                sizeof(DW_smart_unlock_model_T));

  /* external inputs */
  (void)memset(&smart_unlock_model_U, 0, sizeof(ExtU_smart_unlock_model_T));

  /* external outputs */
  (void)memset(&smart_unlock_model_Y, 0, sizeof(ExtY_smart_unlock_model_T));

  /* SystemInitialize for Chart: '<Root>/SmartUnlock' */
  smart_unlock_model_DW.temporalCounter_i1 = 0U;

  /* SystemInitialize for Outport: '<Root>/lock' incorporates:
   *  Chart: '<Root>/SmartUnlock'
   */
  smart_unlock_model_Y.lock = 0U;

  /* Chart: '<Root>/SmartUnlock' */
  smart_unlock_model_DW.is_c3_smart_unlock_model = smart_unlock_model_IN_Init;

  /* Outport: '<Root>/state' incorporates:
   *  Chart: '<Root>/SmartUnlock'
   * */
  smart_unlock_model_Y.state = 0U;
}

/* Model terminate function */
void smart_unlock_model_terminate(void)
{
  /* (no terminate code required) */
}
