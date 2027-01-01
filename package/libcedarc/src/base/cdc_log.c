/*
* Copyright (c) 2019-2025 Allwinner Technology Co., Ltd. ALL rights reserved.
*
* Allwinner is a trademark of Allwinner Technology Co.,Ltd., registered in
* the the people's Republic of China and other countries.
* All Allwinner Technology Co.,Ltd. trademarks are used with permission.
*
* DISCLAIMER
* THIRD PARTY LICENCES MAY BE REQUIRED TO IMPLEMENT THE SOLUTION/PRODUCT.
* IF YOU NEED TO INTEGRATE THIRD PARTY’S TECHNOLOGY (SONY, DTS, DOLBY, AVS OR MPEGLA, ETC.)
* IN ALLWINNERS’SDK OR PRODUCTS, YOU SHALL BE SOLELY RESPONSIBLE TO OBTAIN
* ALL APPROPRIATELY REQUIRED THIRD PARTY LICENCES.
* ALLWINNER SHALL HAVE NO WARRANTY, INDEMNITY OR OTHER OBLIGATIONS WITH RESPECT TO MATTERS
* COVERED UNDER ANY REQUIRED THIRD PARTY LICENSE.
* YOU ARE SOLELY RESPONSIBLE FOR YOUR USAGE OF THIRD PARTY’S TECHNOLOGY.
*
*
* THIS SOFTWARE IS PROVIDED BY ALLWINNER"AS IS" AND TO THE MAXIMUM EXTENT
* PERMITTED BY LAW, ALLWINNER EXPRESSLY DISCLAIMS ALL WARRANTIES OF ANY KIND,
* WHETHER EXPRESS, IMPLIED OR STATUTORY, INCLUDING WITHOUT LIMITATION REGARDING
* THE TITLE, NON-INFRINGEMENT, ACCURACY, CONDITION, COMPLETENESS, PERFORMANCE
* OR MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
* IN NO EVENT SHALL ALLWINNER BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
* SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
* NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
* LOSS OF USE, DATA, OR PROFITS, OR BUSINESS INTERRUPTION)
* HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
* STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
* ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
* OF THE POSSIBILITY OF SUCH DAMAGE.
*/
/*
 * =====================================================================================
 *
 *		 Filename:	cdc_log.c
 *
 *	  Description: Log debug module
 *
 *		  Version:	1.0
 *		  Created:	2020年01月08日 19时39分38秒
 *		 Revision:	none
 *		 Compiler:	gcc
 *
 *		   Author:	YOUR NAME (),
 *		  Company: AllwinnerTech
 *
 * =====================================================================================
 */
#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
#else
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#ifdef __ANDROID__
#include <cutils/properties.h>
#endif
#endif

#include "cdc_log.h"

enum CDC_LOG_LEVEL_TYPE CDC_GLOBAL_LOG_LEVEL = LOG_LEVEL_INFO;

#ifndef __ANDROID__
const char *CDC_LOG_LEVEL_NAME[] = {
	"",
	"",
	[LOG_LEVEL_VERBOSE]  = "VERBOSE",
	[LOG_LEVEL_DEBUG]	 = "DEBUG  ",
	[LOG_LEVEL_INFO]	 = "INFO   ",
	[LOG_LEVEL_WARNING]  = "WARNING",
	[LOG_LEVEL_ERROR]	 = "ERROR  ",
};
#endif

//TODO: set module tag in log
void cdc_log_set_level(unsigned level)
{
	logi("Set log level to %u from %s", level, CONF_FILE_NAME);
#ifdef __ANDROID__
	char val[256];
	property_get("vendor.omx.debuglevel", val, "3");
	if (atoi(val) >= LOG_LEVEL_VERBOSE && atoi(val) <= LOG_LEVEL_ERROR) {
		level = atoi(val);
		logw("Reset log level to %u from property of vendor.cedarc.debuglevel", level);
	}
#endif
	CDC_GLOBAL_LOG_LEVEL = level;
}

#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
void float_to_str(double f, char *buf, int buf_len)
{
	int integer = (int)f;
	double decimal_part = f - integer;

	if (decimal_part < 0) {
		decimal_part = -decimal_part;
		integer = (f < 0 && decimal_part > 1e-9) ? integer - 1 : integer;
	}

	decimal_part = decimal_part * 100 + 0.5;
	int decimal = (int)decimal_part;
	if (decimal >= 100) {
		decimal -= 100;
		integer += 1;
	}
	snprintf(buf, buf_len, "%d.%02d", integer, decimal);
}

int replace_format(char *str, int max_len)
{
	char *src = str;
	char *dst = str;
	int modified = 0;

	while (*src && (dst - str) < max_len - 1) {
		if (*src == '%' && *(src + 1)) {
			char *start = src++;
			int is_float = 0;

			while (*src && ((*src >= '0' && *src <= '9') || *src == '.' || *src == '*' ||
				   *src == 'l' || *src == 'h' || *src == '-' || *src == '+')) {
				src++;
			}

			if (*src == 'f') {
				is_float = 1;
				src++;
			} else if (*src == 'l' && *(src + 1) == 'f') {
				is_float = 1;
				src += 2;
			}

			if (is_float) {
				*dst++ = '%';
				*dst++ = 's';
				modified = 1;
			} else {
				while (start < src) {
					*dst++ = *start++;
				}
			}
		} else if (*src == '%' && *(src + 1) == '%') {
			*dst++ = '%';
			src += 2;
		} else {
			*dst++ = *src++;
		}
	}
	*dst = '\0';
	return modified ? 0 : -1;
}

#define MAX_FLOAT_ARGS 8
void PRINTK_FLOAT(const char *fmt, ...)
{
	char fmt_buf[128];
	strlcpy(fmt_buf, fmt, sizeof(fmt_buf));

	if (replace_format(fmt_buf, sizeof(fmt_buf))) {
		printk("PRINTK_FLOAT: format replacement failed\n");
		return;
	}

	char float_bufs[MAX_FLOAT_ARGS][16];
	const void *args[MAX_FLOAT_ARGS];
	int float_idx = 0, arg_idx = 0;

	va_list ap;
	va_start(ap, fmt);

	const char *pos = fmt_buf;
	while (*pos && arg_idx < MAX_FLOAT_ARGS) {
		if (*pos == '%' && *(pos + 1) == 's') {
			if (float_idx >= MAX_FLOAT_ARGS)
				break;
			double value = va_arg(ap, double);
			float_to_str(value, float_bufs[float_idx], sizeof(float_bufs[float_idx]));
			args[arg_idx++] = float_bufs[float_idx];
			float_idx++;
			pos += 2;
		} else if (*pos == '%' && *(pos + 1)) {
			args[arg_idx++] = (void *)(uintptr_t)va_arg(ap, int);
			pos += 2;
		} else {
			pos++;
		}
	}

	va_end(ap);
	vprintk(fmt_buf, (va_list)args);
}
#endif