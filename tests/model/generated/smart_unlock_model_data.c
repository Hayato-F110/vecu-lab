/*
 * smart_unlock_model_data.c
 *
 * Trial License - for use to evaluate programs for possible purchase as
 * an end-user only.
 *
 * Code generation for model "smart_unlock_model".
 *
 * Model version              : 1.1
 * Simulink Coder version : 26.2 (R2026b) 22-May-2026
 * C source code generated on : Sat Dec 26 15:04:49 2026
 *
 * Target selection: grt.tlc
 * Note: GRT includes extra infrastructure and instrumentation for prototyping
 * Embedded hardware selection: Intel->x86-64 (Linux 64)
 * Code generation objectives: Unspecified
 * Validation result: Not run
 */

#include "smart_unlock_model.h"

/* Block parameters (default storage) */
P_smart_unlock_model_T smart_unlock_model_P = {
  /* Mask Parameter: Requested_const
   * Referenced by: '<S5>/Constant'
   */
  1U,

  /* Mask Parameter: NoReason_const
   * Referenced by: '<S4>/Constant'
   */
  0U,

  /* Mask Parameter: DoorUnknown_const
   * Referenced by: '<S1>/Constant'
   */
  0U,

  /* Expression: uint32(round(10/Ts))
   * Referenced by: '<Root>/TimeoutCycles'
   */
  1000U,

  /* Computed Parameter: MotionByLimit_Threshold
   * Referenced by: '<S2>/MotionByLimit'
   */
  5U,

  /* Computed Parameter: ReasonByLimit_Threshold
   * Referenced by: '<S2>/ReasonByLimit'
   */
  5U,

  /* Expression: uint8(2)
   * Referenced by: '<S2>/REASON_UNKNOWN'
   */
  2U,

  /* Expression: uint8(1)
   * Referenced by: '<S2>/REASON_DRIVING'
   */
  1U,

  /* Expression: uint8(0)
   * Referenced by: '<S2>/REASON_NONE'
   */
  0U,

  /* Computed Parameter: ReasonByValid_Threshold
   * Referenced by: '<S2>/ReasonByValid'
   */
  251U,

  /* Expression: uint8(0)
   * Referenced by: '<S2>/NO_DENY'
   */
  0U,

  /* Computed Parameter: DenyIfRequested_Threshold
   * Referenced by: '<S2>/DenyIfRequested'
   */
  1U,

  /* Expression: uint8(0)
   * Referenced by: '<S2>/MOTION_UNKNOWN'
   */
  0U,

  /* Expression: uint8(2)
   * Referenced by: '<S2>/MOTION_DRIVING'
   */
  2U,

  /* Expression: uint8(1)
   * Referenced by: '<S2>/MOTION_STOPPED'
   */
  1U,

  /* Computed Parameter: MotionByValid_Threshold
   * Referenced by: '<S2>/MotionByValid'
   */
  251U
};
