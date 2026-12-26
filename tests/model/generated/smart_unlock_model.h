/*
 * smart_unlock_model.h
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

#ifndef smart_unlock_model_h_
#define smart_unlock_model_h_
#ifndef smart_unlock_model_COMMON_INCLUDES_
#define smart_unlock_model_COMMON_INCLUDES_
#include "rtwtypes.h"
#include "rtw_continuous.h"
#include "rtw_solver.h"
#include "math.h"
#endif                                 /* smart_unlock_model_COMMON_INCLUDES_ */

#include "smart_unlock_model_types.h"
#include <stddef.h>
#include <string.h>

/* Macros for accessing real-time model data structure */
#ifndef rtmGetErrorStatus
#define rtmGetErrorStatus(rtm)         ((rtm)->errorStatus)
#endif

#ifndef rtmSetErrorStatus
#define rtmSetErrorStatus(rtm, val)    ((rtm)->errorStatus = (val))
#endif

/* Block states (default storage) for system '<Root>' */
typedef struct {
  uint32_T temporalCounter_i1;         /* '<Root>/SmartUnlock' */
  uint8_T is_c3_smart_unlock_model;    /* '<Root>/SmartUnlock' */
} DW_smart_unlock_model_T;

/* External inputs (root inport signals with default storage) */
typedef struct {
  uint8_T request;                     /* '<Root>/request' */
  uint8_T door;                        /* '<Root>/door' */
  uint8_T speed;                       /* '<Root>/speed' */
} ExtU_smart_unlock_model_T;

/* External outputs (root outports fed by signals with default storage) */
typedef struct {
  uint8_T lock;                        /* '<Root>/lock' */
  uint8_T fault;                       /* '<Root>/fault' */
  uint8_T deny;                        /* '<Root>/deny' */
  uint8_T motion;                      /* '<Root>/motion' */
  uint8_T state;                       /* '<Root>/state' */
} ExtY_smart_unlock_model_T;

/* Parameters (default storage) */
struct P_smart_unlock_model_T_ {
  uint8_T Requested_const;             /* Mask Parameter: Requested_const
                                        * Referenced by: '<S5>/Constant'
                                        */
  uint8_T NoReason_const;              /* Mask Parameter: NoReason_const
                                        * Referenced by: '<S4>/Constant'
                                        */
  uint8_T DoorUnknown_const;           /* Mask Parameter: DoorUnknown_const
                                        * Referenced by: '<S1>/Constant'
                                        */
  uint32_T TimeoutCycles_Value;        /* Expression: uint32(round(10/Ts))
                                        * Referenced by: '<Root>/TimeoutCycles'
                                        */
  uint8_T MotionByLimit_Threshold;/* Computed Parameter: MotionByLimit_Threshold
                                   * Referenced by: '<S2>/MotionByLimit'
                                   */
  uint8_T ReasonByLimit_Threshold;/* Computed Parameter: ReasonByLimit_Threshold
                                   * Referenced by: '<S2>/ReasonByLimit'
                                   */
  uint8_T REASON_UNKNOWN_Value;        /* Expression: uint8(2)
                                        * Referenced by: '<S2>/REASON_UNKNOWN'
                                        */
  uint8_T REASON_DRIVING_Value;        /* Expression: uint8(1)
                                        * Referenced by: '<S2>/REASON_DRIVING'
                                        */
  uint8_T REASON_NONE_Value;           /* Expression: uint8(0)
                                        * Referenced by: '<S2>/REASON_NONE'
                                        */
  uint8_T ReasonByValid_Threshold;/* Computed Parameter: ReasonByValid_Threshold
                                   * Referenced by: '<S2>/ReasonByValid'
                                   */
  uint8_T NO_DENY_Value;               /* Expression: uint8(0)
                                        * Referenced by: '<S2>/NO_DENY'
                                        */
  uint8_T DenyIfRequested_Threshold;
                                /* Computed Parameter: DenyIfRequested_Threshold
                                 * Referenced by: '<S2>/DenyIfRequested'
                                 */
  uint8_T MOTION_UNKNOWN_Value;        /* Expression: uint8(0)
                                        * Referenced by: '<S2>/MOTION_UNKNOWN'
                                        */
  uint8_T MOTION_DRIVING_Value;        /* Expression: uint8(2)
                                        * Referenced by: '<S2>/MOTION_DRIVING'
                                        */
  uint8_T MOTION_STOPPED_Value;        /* Expression: uint8(1)
                                        * Referenced by: '<S2>/MOTION_STOPPED'
                                        */
  uint8_T MotionByValid_Threshold;/* Computed Parameter: MotionByValid_Threshold
                                   * Referenced by: '<S2>/MotionByValid'
                                   */
};

/* Real-time Model Data Structure */
struct tag_RTM_smart_unlock_model_T {
  const char_T *errorStatus;
};

/* Block parameters (default storage) */
extern P_smart_unlock_model_T smart_unlock_model_P;

/* Block states (default storage) */
extern DW_smart_unlock_model_T smart_unlock_model_DW;

/* External inputs (root inport signals with default storage) */
extern ExtU_smart_unlock_model_T smart_unlock_model_U;

/* External outputs (root outports fed by signals with default storage) */
extern ExtY_smart_unlock_model_T smart_unlock_model_Y;

/* Model entry point functions */
extern void smart_unlock_model_initialize(void);
extern void smart_unlock_model_step(void);
extern void smart_unlock_model_terminate(void);

/* Real-time Model object */
extern RT_MODEL_smart_unlock_model_T *const smart_unlock_model_M;

/*-
 * The generated code includes comments that allow you to trace directly
 * back to the appropriate location in the model.  The basic format
 * is <system>/block_name, where system is the system number (uniquely
 * assigned by Simulink) and block_name is the name of the block.
 *
 * Use the MATLAB hilite_system command to trace the generated code back
 * to the model.  For example,
 *
 * hilite_system('<S3>')    - opens system 3
 * hilite_system('<S3>/Kp') - opens and selects block Kp which resides in S3
 *
 * Here is the system hierarchy for this model
 *
 * '<Root>' : 'smart_unlock_model'
 * '<S1>'   : 'smart_unlock_model/DoorUnknown'
 * '<S2>'   : 'smart_unlock_model/InputJudge'
 * '<S3>'   : 'smart_unlock_model/SmartUnlock'
 * '<S4>'   : 'smart_unlock_model/InputJudge/NoReason'
 * '<S5>'   : 'smart_unlock_model/InputJudge/Requested'
 */
#endif                                 /* smart_unlock_model_h_ */
