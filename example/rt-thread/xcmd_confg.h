#ifndef XCMD_CONFG_H
#define XCMD_CONFG_H

/* Conservative defaults for a small RTOS target. Increase if RAM allows. */
#define XCMD_LINE_MAX_LENGTH   (64)
#define XCMD_HISTORY_MAX_NUM   (4)
#define XCMD_PARAM_MAX_NUM     (8)

/* Demo examples keep the optional logo banner; set 0 to drop it. */
#define XCMD_ENABLE_LOGO       (1)

#endif /* XCMD_CONFG_H */
