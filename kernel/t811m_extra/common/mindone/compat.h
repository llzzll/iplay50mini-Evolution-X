/* SPDX-License-Identifier: GPL-2.0 */
/* T811M 6.18-only API definitions for the backlight drivers. */
#pragma once
#define MINDONE_I2C_PROBE(fn) .probe = (fn)
#define MINDONE_PWM_APPLY_STATE(pwm,state) pwm_apply_might_sleep((pwm),(state))
#define MINDONE_PWMCHIP_PARENT(chip) pwmchip_parent(chip)
#define MINDONE_PWM_OPS_OWNER
#define MINDONE_PWMCHIP_MEMBER
#define MINDONE_PWMCHIP_ALLOC(_dev,_npwm,_type) devm_pwmchip_alloc((_dev),(_npwm),sizeof(_type))
#define MINDONE_PWMCHIP_PRIV(_chip,_type) ((_type *)pwmchip_get_drvdata(_chip))
#define MINDONE_PWMCHIP_INIT(_chip,_dev) do { } while (0)
#define MINDONE_GENPD_OPP_TO_PSTATE(genpd,fn) do { } while (0)
