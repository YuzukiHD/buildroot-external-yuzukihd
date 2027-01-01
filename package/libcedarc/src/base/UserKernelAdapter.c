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
#include "UserKernelAdapter.h"
#include "cdc_log.h"
#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/random.h>

int kernel_write_file(unsigned char *data0, int size0, unsigned char *data1, int size1, char *file_name)
{
    mm_segment_t old_fs;
    int ret = 0;
    FILE_STRUCT *fp = NULL;

    old_fs = get_fs();
    set_fs(KERNEL_DS);

    fp = filp_open(file_name, O_CREAT|O_RDWR, 0600);
    if (IS_ERR(fp)) {
        loge("open file failed");
        fp = NULL;
        set_fs(old_fs);
        return -1;
    }

    if (data0 && size0 > 0) {
        ret = vfs_write(fp, (char __user *)data0, size0, &fp->f_pos);
    }
    if (data1 && size1 > 0) {
        ret = vfs_write(fp, (char __user *)data1, size1, &fp->f_pos);
    }
	filp_close(fp, NULL);
    fp = NULL;
    set_fs(old_fs);
    return 0;
}

int kernel_mutex_init(struct mutex *p_mutex)
{
    mutex_init(p_mutex);
    return 0;
}

int get_random_number(void)
{
    unsigned int random;
    get_random_bytes(&random, sizeof(random));
    return (int)random;
}

#else
#include <stdlib.h>
#include <stdio.h>
#include <time.h>

int user_write_file(unsigned char *data0, int size0, unsigned char *data1, int size1, char *file_name)
{
    FILE_STRUCT *fp = NULL;

    fp = fopen(file_name, "wb");

    if(fp == NULL) {
        logw("open thumb data file failed: %s",file_name);
        return -1;
    }
    if (data0 && size0 > 0)
        fwrite(data0, size0, 1, fp);
    if (data1 && size1 > 0)
        fwrite(data1, size1, 1, fp);
    fclose(fp);
    fp = NULL;
    return 0;
}

int user_write_file_fd(unsigned char *data0, int size0, unsigned char *data1, int size1, FILE_STRUCT *fp)
{
    if(fp == NULL) {
        logw("open thumb data file failed: %p", fp);
        return -1;
    }
    if (data0 && size0 > 0)
        fwrite(data0, size0, 1, fp);
    if (data1 && size1 > 0)
        fwrite(data1, size1, 1, fp);
    return 0;
}

int get_random_number(void)
{
    int random;
    long long curr;
    struct timespec t;

    t.tv_sec = t.tv_nsec = 0;
    clock_gettime(CLOCK_MONOTONIC, &t);
    curr = ((long long)(t.tv_sec)*1000000000LL + t.tv_nsec)/1000LL;

    srand(curr);
    random = rand() % 255;
    return random;
}

#endif

/*
int ComputeLbcParameter(ve_lbc_in_param* in_param, ve_lbc_out_param* out_param)
{
    unsigned int is_lossy  = 1;
	unsigned int seg_rc_en = 1;
    unsigned int lbc_align = 256;
    unsigned int seg_w     = 16;
    unsigned int seg_h     = 8;
    unsigned int bitdepth  = 8;
    unsigned int cmp_ratio = 683; //*1x:1024; 1.2x:854; 1.5x: 683; 2x:512; 2.5x: 410
	unsigned int frm_w_align = ALIGN_XXB(seg_w, in_param->nWidht);
	//When ref LBC compressing, it also fills the upper and lower borders with 4 lines
	//16aligh,then plus 4,final 8aligh
    unsigned int frm_h_align = ALIGN_XXB(8, ALIGN_XXB(16, in_param->nHeight)+4);
	unsigned int seg_tar_bits = 0;
	unsigned int segline_tar_bits = 0;
	unsigned int seg_num = frm_w_align/seg_w;
    unsigned int buffer_size = 0;
    unsigned int bs_buffer_size = 0;
    unsigned int info_buffer_size = 0;

	if(in_param->eLbcMode == LBC_MODE_DISABLE)
        return 0;
    else if(in_param->eLbcMode == LBC_MODE_1_0X)
        cmp_ratio = 1024;
	else if(in_param->eLbcMode == LBC_MODE_1_5X)//* 1.5x
		cmp_ratio = 683;
	else if(in_param->eLbcMode == LBC_MODE_2_0X)//* 2x
		cmp_ratio = 512;
	else if(in_param->eLbcMode == LBC_MODE_2_5X)//* 2.5x
		cmp_ratio = 410;
	else if(in_param->eLbcMode == LBC_MODE_NO_LOSSY)//* is no lossy
		is_lossy = 0;

	if(is_lossy == 0)
	{
		unsigned int c_busrt_num_lenth = 8;
		unsigned int align_c = 8;
		unsigned int mb_num = 6;
		unsigned int sb_num = 2;
		unsigned int lossless_add_bits = c_busrt_num_lenth + align_c  - 1 + 2*mb_num*sb_num + 8*mb_num*sb_num;
		seg_tar_bits = ((seg_w*seg_h*bitdepth*3/2 + lossless_add_bits + lbc_align - 1)/lbc_align)*lbc_align;
		segline_tar_bits = seg_num*seg_tar_bits;
	}
	else
	{
		seg_tar_bits = ((seg_w*seg_h*bitdepth*cmp_ratio*3/2/1024)/lbc_align)*lbc_align;
		if(seg_rc_en == 1)
		{
			segline_tar_bits = (frm_w_align*seg_h*bitdepth*3/2*cmp_ratio/1024);
			segline_tar_bits = ALIGN_XXB(lbc_align,segline_tar_bits);
		}
		else
		{
			segline_tar_bits = seg_num*seg_tar_bits;
		}
	}

    bs_buffer_size = segline_tar_bits* frm_h_align/seg_h;
    info_buffer_size =  (((frm_w_align / seg_w + 16 - 1) / 16) * 16 * (frm_h_align/ seg_h))*2;
    info_buffer_size = ALIGN_XXB(4096, info_buffer_size);

    logv("info_buffer_size = %d, frm_w_align = %d, seg_w = %d, frm_h_align = %d, seg_h = %d",
        info_buffer_size, frm_w_align, seg_w, frm_h_align, seg_h);

    buffer_size= (bs_buffer_size+7) / 8 + info_buffer_size;

    int ext_size = 8*1024;
    buffer_size = buffer_size + ext_size;
    buffer_size = ALIGN_XXB(4096, buffer_size);
    logv("ext_size = %d", ext_size);

    logv("buffer_size = %d, bs_buffer_size = %d, info_buffer_size = %d",
           buffer_size,  bs_buffer_size, info_buffer_size);

    out_param->header_size      = info_buffer_size;
    out_param->buffer_size      = buffer_size;
    out_param->seg_tar_bits     = seg_tar_bits;
    out_param->segline_tar_bits = segline_tar_bits;
    out_param->is_lossy = is_lossy;
    out_param->seg_rc_en = seg_rc_en;

    logv("in: w&h = %d,%d, lbcMode = %d",
         frm_w_align, frm_h_align, in_param->eLbcMode);
    logv("out: bufSize = %d, seg_bits = 0x%x, segline_bits = 0x%x, is_lossy = %d, seg_rc_en = %d",
         out_param->buffer_size, out_param->seg_tar_bits, out_param->segline_tar_bits,
         out_param->is_lossy, out_param->seg_rc_en);

	return 0;
}
*/
