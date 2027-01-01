
/*
* Copyright (c) 2008-2016 Allwinner Technology Co. Ltd.
* All rights reserved.
*
* File : CdcSysinfo.c
* Description :
* History :
*   Author  : xyliu <xyliu@allwinnertech.com>
*   Date    : 2016/04/13
*   Comment :
*
*
*/

#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
#else
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#endif

#include "UserKernelAdapter.h"
#include "cdc_log.h"
#include "CdcUtil.h"

unsigned int ComputeLcm(unsigned int a, unsigned int b)
{
	unsigned int ret = 0, oriA = a, oriB = b, tmp = 1;
	while (b != 0) {
		tmp = a % b;
		a = b;
		b = tmp;
	}
	tmp = a;
	ret = oriA * oriB / tmp;
	return ret;
}
int ComputeLbcParameter(ve_lbc_in_param* in_param, ve_lbc_out_param* out_param, unsigned int bReduceBuf)
{
    unsigned int is_lossy  = 1;
	unsigned int seg_rc_en = 1;
    unsigned int lbc_align = 256, info_algin_bits = 256;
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
    unsigned int seg_info_bits = 0, segline_info_bits = 0, segline_sseInfo_bits = 0;
	int seg_num_in_frm_hgt = 0, seg_num_in_frm_wth = 0;
    unsigned int frame_info_bits = 0;
    unsigned int frame_sse_info_bits = 0;
    unsigned int frame_bs_bits = 0;
    unsigned int search_h = 32;
    unsigned long segLineAlign = 0;
	int segline_info_align = 0;
	seg_num_in_frm_wth = frm_w_align / seg_w;
	seg_num_in_frm_hgt = frm_h_align / seg_h;
	seg_info_bits = 16;
	segline_info_bits = seg_info_bits * seg_num_in_frm_wth;
	segline_sseInfo_bits = 16 * seg_num_in_frm_wth;
	int searchHeight = search_h / 16, mvStep = 2, reserveLine = 14;
	int mult0 = 1, mult1 = 2, deltaDiff = 0;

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
	if (seg_rc_en) {
		if (in_param->eLbcMode == LBC_MODE_1_1X)
			cmp_ratio = 931;
		else if (in_param->eLbcMode == LBC_MODE_1_2X)
			cmp_ratio = 853;
		else if (in_param->eLbcMode == LBC_MODE_1_3X)
			cmp_ratio = 788;
		else if (in_param->eLbcMode == LBC_MODE_1_4X)
			cmp_ratio = 731;
		else if (in_param->eLbcMode == LBC_MODE_1_6X)
			cmp_ratio = 640;
		else if (in_param->eLbcMode == LBC_MODE_1_7X)
			cmp_ratio = 602;
		else if (in_param->eLbcMode == LBC_MODE_1_8X)
			cmp_ratio = 569;
		else if (in_param->eLbcMode == LBC_MODE_1_9X)
			cmp_ratio = 540;
	}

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
			segline_tar_bits = (frm_w_align*seg_h*bitdepth*cmp_ratio*3/2/1024);
			segline_tar_bits = ALIGN_XXB(lbc_align,segline_tar_bits);
		}
		else
		{
			segline_tar_bits = seg_num*seg_tar_bits;
		}
	}
    if(in_param->lbc_sse_write)
    {
        segline_info_bits = ((segline_info_bits + (info_algin_bits / 2) - 1) / (info_algin_bits / 2))
                             * (info_algin_bits / 2);

        segline_sseInfo_bits = ((segline_sseInfo_bits + (info_algin_bits / 2) - 1) / (info_algin_bits / 2))
                             * (info_algin_bits / 2);
    }
    else
        segline_info_bits = ((segline_info_bits + (info_algin_bits) - 1) / (info_algin_bits))
                             * (info_algin_bits);

    frame_info_bits = segline_info_bits * seg_num_in_frm_hgt;
    frame_sse_info_bits = segline_sseInfo_bits * seg_num_in_frm_hgt;

    bs_buffer_size = segline_tar_bits* frm_h_align/seg_h;
	if (bReduceBuf) {
		if (frm_h_align != 8) {
			info_buffer_size =  ((frame_info_bits + frame_sse_info_bits + 511) / 512) * (512);// unit bits
			segline_info_align = ((segline_info_bits + segline_sseInfo_bits + 511) / 512) * (512);
			out_param->info_lcm = ComputeLcm(segline_info_align, 8192); // unit bits
			mult0 = out_param->info_lcm / segline_info_align;

			if (info_buffer_size % out_param->info_lcm)
				info_buffer_size = (info_buffer_size / out_param->info_lcm + 1) * out_param->info_lcm;

			mult1 = info_buffer_size / segline_info_align;
			deltaDiff = ((mult1 - seg_num_in_frm_hgt - 1) % 2) == 0 ? (mult1 - seg_num_in_frm_hgt - 1) : (mult1 - seg_num_in_frm_hgt - 2);

			if (deltaDiff > searchHeight + mvStep + reserveLine) {
				out_param->info_gap = segline_info_align * deltaDiff;
			} else {
				out_param->info_gap = segline_info_align * (searchHeight + mvStep + reserveLine); // unit:bits
				if (out_param->info_gap % out_param->info_lcm != 0)
					out_param->info_gap = (out_param->info_gap / out_param->info_lcm + 1) * out_param->info_lcm;
				info_buffer_size = info_buffer_size + out_param->info_gap;
			}

			out_param->info_gap = out_param->info_gap / 8; // unit byte
			info_buffer_size = info_buffer_size / 8; // unit byte
		}
	} else {
		info_buffer_size =  (frame_info_bits + frame_sse_info_bits + 7) / 8;
		info_buffer_size = ALIGN_XXB(1024, info_buffer_size + 64);
	}

    logv("info_buffer_size = %d, frm_w_align = %d, seg_w = %d, frm_h_align = %d, seg_h = %d",
        info_buffer_size, frm_w_align, seg_w, frm_h_align, seg_h);

	if (bReduceBuf) {
		if (frm_h_align != 8) {
			buffer_size = bs_buffer_size; // unit bits
			out_param->data_lcm = ComputeLcm(segline_tar_bits, 8192); // unit bits
			mult0 = out_param->data_lcm / segline_tar_bits;

			if (buffer_size % out_param->data_lcm)
				buffer_size = (buffer_size / out_param->data_lcm + 1) * out_param->data_lcm;

			mult1 = buffer_size / segline_tar_bits;
			deltaDiff = ((mult1 - seg_num_in_frm_hgt - 1) % 2) == 0 ? (mult1 - seg_num_in_frm_hgt - 1) : (mult1 - seg_num_in_frm_hgt - 2);

			if (deltaDiff > searchHeight + mvStep + reserveLine) {
				out_param->data_gap = segline_tar_bits * deltaDiff;
			} else {
				out_param->data_gap = segline_tar_bits * (searchHeight + mvStep + reserveLine); // unit bits
				if (out_param->data_gap % out_param->data_lcm != 0)
					out_param->data_gap = (out_param->data_gap / out_param->data_lcm + 1) * out_param->data_lcm;
				buffer_size = buffer_size + out_param->data_gap;
			}

			out_param->data_gap = out_param->data_gap / 8; // unit byte
			buffer_size = buffer_size / 8; // unit byte
		}
	} else {
		buffer_size = ((bs_buffer_size+7) / 8);
		buffer_size = ALIGN_XXB(1024, buffer_size + 64);
	}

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
    logv("out: frame_info_bits = %d, frame_sse_info_bits = %d, buffer_size = %d, info_buffer_size = %d",
         frame_info_bits,frame_sse_info_bits,
         buffer_size, info_buffer_size);
    logv("out: segline_info_bits = %d, seg_num_in_frm_hgt = %d, segline_sseInfo_bits = %d",
         segline_info_bits,seg_num_in_frm_hgt,
         segline_sseInfo_bits);
    logv("data_gap: %d, info_gap: %d, segline_tar_byte: %d", out_param->data_gap, out_param->info_gap, segline_tar_bits/8);

	return 0;
}

int procInfo_initMem(struct ve_channel_proc_info *proc_info_mgr)
{
    if(proc_info_mgr == NULL)
    {
        loge("param error");
        return -1;
    }

    if(proc_info_mgr->base_info_data == NULL)
    {
        proc_info_mgr->base_info_data = MALLOC(BASE_PROC_BUF_LEN);
        if(proc_info_mgr->base_info_data == NULL)
        {
            loge("malloc failed, size = %d", BASE_PROC_BUF_LEN);
            return -1;
        }
		memset(proc_info_mgr->base_info_data, 0, BASE_PROC_BUF_LEN);
        proc_info_mgr->advance_info_data = MALLOC(ADVANCE_PROC_BUF_LEN);
        if(proc_info_mgr->advance_info_data == NULL)
        {
            loge("malloc failed, size = %d", ADVANCE_PROC_BUF_LEN);
            return -1;
        }
		memset(proc_info_mgr->advance_info_data, 0, ADVANCE_PROC_BUF_LEN);
    }
    return 0;
}

void procInfo_DestroyMem(struct ve_channel_proc_info *proc_info_mgr)
{
    if(proc_info_mgr == NULL)
    {
        loge("param error");
        return ;
    }

    if(proc_info_mgr->base_info_data)
    {
        FREE(proc_info_mgr->base_info_data);
        proc_info_mgr->base_info_data = NULL;
    }

    if(proc_info_mgr->advance_info_data)
    {
        FREE(proc_info_mgr->advance_info_data);
        proc_info_mgr->advance_info_data = NULL;
    }
}

#define FORCE_PRINTF_PEROID_CNT (0)

void StiaticTime_GetStartTime(StaticTImeInfo *pTimeInfo)
{
    pTimeInfo->startTime = getCurrentTime();
}

void StiaticTime_GetEndTime(StaticTImeInfo *pTimeInfo,
                                        int64_t nBigTimeBase /* us*/,
                                        int64_t nBigTimeStep /* us*/,
                                        int printfPeroidCnt, int nPrivate, const char* name)
{
    int i = 0;
    pTimeInfo->endTime = getCurrentTime();

    if(pTimeInfo->startTime == 0)
        return ;

    int64_t diff = pTimeInfo->endTime - pTimeInfo->startTime;
    pTimeInfo->totalTime += diff;
    pTimeInfo->cnt++;
    pTimeInfo->avrTime = pTimeInfo->totalTime/pTimeInfo->cnt;
    pTimeInfo->nBigTime = nBigTimeBase;

    if(diff > pTimeInfo->maxtime)
        pTimeInfo->maxtime = diff;

    if(diff >= pTimeInfo->nBigTime)
    {
        pTimeInfo->bigCnt[0]++;
        for(i = 1; i < CDC_STATCI_TIME_INFO_MAX_BIG_TIME_NUM; i++)
        {
            if(diff >=(pTimeInfo->nBigTime + nBigTimeStep*(i)) )
                pTimeInfo->bigCnt[i]++;
        }
    }

    if(FORCE_PRINTF_PEROID_CNT != 0)
        printfPeroidCnt = FORCE_PRINTF_PEROID_CNT;

    if(pTimeInfo->cnt%printfPeroidCnt == 0)
    {
        logw("[%d], %s: curTime = %lld, avrTime = %lld, maxTime = %lld, cnt = %lld, peroidCnt = %d",
             nPrivate, name, diff, pTimeInfo->avrTime, pTimeInfo->maxtime,
             pTimeInfo->cnt, printfPeroidCnt);

        logw("[%d], %s: bigCnt[%lld] = %lld, bigCnt[%lld] = %lld, bigCnt[%lld] = %lld, bigCnt[%lld] = %lld, bigCnt[%lld] = %lld",
                     nPrivate, name,
                     pTimeInfo->nBigTime,                  pTimeInfo->bigCnt[0],
                     pTimeInfo->nBigTime + nBigTimeStep,   pTimeInfo->bigCnt[1],
                     pTimeInfo->nBigTime + nBigTimeStep*2, pTimeInfo->bigCnt[2],
                     pTimeInfo->nBigTime + nBigTimeStep*3, pTimeInfo->bigCnt[3],
                     pTimeInfo->nBigTime + nBigTimeStep*4, pTimeInfo->bigCnt[4]);
    }
}


void StiaticTime_CompulteTimeDiff(StaticTImeInfo *pTimeInfo,
                                        StaticTImeInfo *pTimeInfo1, StaticTImeInfo *pTimeInfo2,
                                        int64_t nBigTimeBase /* us*/,
                                        int64_t nBigTimeStep /* us*/,
                                        int printfPeroidCnt, int nPrivate, const char* name)
{
    int i = 0;

    if(pTimeInfo1->cnt != pTimeInfo2->cnt)
        logv("***[%d] cnt not the same: %lld, %lld",nPrivate, pTimeInfo1->cnt, pTimeInfo2->cnt);

    int64_t diff2 = pTimeInfo2->endTime - pTimeInfo2->startTime;
    int64_t diff1 = pTimeInfo1->endTime - pTimeInfo1->startTime;
    int64_t diff = diff2 - diff1;

    pTimeInfo->totalTime += diff;
    pTimeInfo->cnt++;
    pTimeInfo->avrTime = pTimeInfo->totalTime/pTimeInfo->cnt;
    pTimeInfo->nBigTime = nBigTimeBase;

    if(diff > pTimeInfo->maxtime)
        pTimeInfo->maxtime = diff;

    if(diff >= pTimeInfo->nBigTime)
    {
        pTimeInfo->bigCnt[0]++;
        for(i = 1; i < CDC_STATCI_TIME_INFO_MAX_BIG_TIME_NUM; i++)
        {
            if(diff >=(pTimeInfo->nBigTime + nBigTimeStep*(i)) )
                pTimeInfo->bigCnt[i]++;
        }
    }

    if(FORCE_PRINTF_PEROID_CNT != 0)
        printfPeroidCnt = FORCE_PRINTF_PEROID_CNT;

    if(pTimeInfo->cnt%printfPeroidCnt == 0)
    {
        logd("*[%d], %s: curTime = %lld, avrTime = %lld, maxTime = %lld, cnt = %lld, peroidCnt = %d",
             nPrivate, name, diff, pTimeInfo->avrTime, pTimeInfo->maxtime,
             pTimeInfo->cnt, printfPeroidCnt);

        logd("*[%d], %s: bigCnt[%lld] = %lld, bigCnt[%lld] = %lld, bigCnt[%lld] = %lld, bigCnt[%lld] = %lld, bigCnt[%lld] = %lld",
                     nPrivate, name,
                     pTimeInfo->nBigTime,                  pTimeInfo->bigCnt[0],
                     pTimeInfo->nBigTime + nBigTimeStep,   pTimeInfo->bigCnt[1],
                     pTimeInfo->nBigTime + nBigTimeStep*2, pTimeInfo->bigCnt[2],
                     pTimeInfo->nBigTime + nBigTimeStep*3, pTimeInfo->bigCnt[3],
                     pTimeInfo->nBigTime + nBigTimeStep*4, pTimeInfo->bigCnt[4]);
    }

}

