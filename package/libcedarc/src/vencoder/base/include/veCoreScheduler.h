/*
* Copyright (c) 2008-2022 Allwinner Technology Co. Ltd.
* All rights reserved.
*
* File : veCoreScheduler.c
* Description :
* History :
*   Author  : wangxiwang <wangxiwang@allwinnertech.com>
*   Date    : 2022/07/13
*   Comment :
*/
/* Notice: It's video engine driver API, Don't modify it in user space. */
#ifndef _VE_CORE_SCHEDULER_H_
#define _VE_CORE_SCHEDULER_H_

#include "typedef.h"
#include "vencoder.h"
#include "FrameBufferManager.h"

//#include "venc_common.h"
// #include "h264enc.h"

typedef void* VeCoreScheduler;

typedef struct VcsChannelRegConfNode VcsChannelRegConfNode;

typedef struct {
    unsigned output_read_info  : 1;  //*[0]
    unsigned reset_ve_core     : 1;  //*[1]
    unsigned revered           : 30; //*[2:31]
}VcuReg_FrameCtrlCfg;

//* lenght of the struct is 4*8 byte
//* donot change the order of number
typedef struct {
    unsigned int        input_cfg_msb_addr;
    unsigned int        input_cfg_lsb_addr;
    unsigned int        input_cfg_size;//*(32bit word), buffer must 64byte-align
    VcuReg_FrameCtrlCfg frame_ctrl_cfg;
    unsigned int        output_info_msb_addr;
    unsigned int        output_info_lsb_addr;
    unsigned int        reserverd;
    unsigned int        frame_limit_cycle;
}VcuRegFrameConfInfo;

typedef struct VcsRegFrameBufInfo
{
    DdrBuf sVcsInRegBuf;

    unsigned char* pInBufVirAddrTmp;
    unsigned int   nInBufSizeTmp;

    DdrBuf sVcsOutRegBuf;
}VcsRegFrameBufInfo;

#define VCS_MAX_UPDATE_REG_CONF_NUM (2)

typedef struct VcsUpdateRegConfInfo
{
    unsigned char*      pRegConfBuf;
    unsigned int        nRegConfBufSize;
    unsigned int        nFrameLimitCycle;
    VcuReg_FrameCtrlCfg mFrameCtrlCfg;
    int                 nCodingType;   //* for h264/h265, I_SLICE or P_SLICE
    int                 bIsMainFrame;  //* for jpeg, 1: main frame, 0: thumb frame;
    int                 bHadThumbFrameRegConf; //* for jpeg, 1: continue encode thumb Frame after encode main frame
}VcsUpdateRegConfInfo;

typedef struct VcsUpdateRegConfParam
{
    VcsUpdateRegConfInfo mUpdateInfo[VCS_MAX_UPDATE_REG_CONF_NUM];
    unsigned int         nUpdateNum;
}VcsUpdateRegConfParam;

typedef struct VcsChannelRegConf
{
    unsigned int channelId;
    unsigned int nCodecType;//* VENC_CODEC_JPEG, VENC_CODEC_H264_VER2, VENC_CODEC_H265
    unsigned int nChannel;
    unsigned int sensor_id;
    unsigned int bk_id;
    int          bOnlineChannel;
    void        *ispCtx;
    void        *pIspinfo;

    unsigned int        bHoldByVeHw;
             int        nRegUpdateCnt;
             int        bReUseRegConf; //* use the same frame-reg-conf
             int        nCodingType;   //* for h264/h265, I_SLICE or P_SLICE
             int        bIsMainFrame;  //* for jpeg, 1: main frame, 0: thumb frame;
             int        bHadThumbFrameRegConf; //* for jpeg, 1: continue encode thumb Frame after encode main frame

    VcsRegFrameBufInfo  mBufInfo;
    VcuRegFrameConfInfo mFrameConf;
    void*               pChannelCxt;
    VencInputBuffer    *pInputBuffer;

    int                 bValidFlag;
}VcsChannelRegConf;

struct VcsChannelRegConfNode
{
    VcsChannelRegConf         chRegConf;
    VcsChannelRegConfNode*    next;
};

typedef struct VcsRegConfGroup
{
    VcsChannelRegConfNode *groupQueue;

	DdrBuf sGroupBuf;

    unsigned int           nFrameConfNum;
             int           veCoreId;
             int           groupId;
    unsigned int           bHoldByHwFlag; //* 1: the group had set to hardware(ve-core)

    unsigned int           bOnlineS0B0Enable;
    unsigned int           bOnlineS0B1Enable;
    unsigned int           bOnlineS1B0Enable;
    unsigned int           bOnlineS1B1Enable;
    unsigned int           bOnlineChannel;
}VcsRegConfGroup;


typedef struct EncodeDoneInfo
{
    VcsChannelRegConf *pRegConf;
    VencInputBuffer   *pInputBuffer;
    unsigned int       bFrameErrorFlag;
    unsigned int       bFrameDropFlag;
	long long          int_start;
	long long          int_end;
    long long          int_time;
} EncodeDoneInfo;

struct VcsCreateInfo {
    unsigned int bOnlineChannel;
    unsigned int bVcuAutoMode;
    // unsigned int nFrameNumInGroup;
    unsigned int nCodecType;//* VENC_CODEC_JPEG, VENC_CODEC_H264_VER2, VENC_CODEC_H265
    unsigned int nChannel;
    unsigned int sensor_id;
    unsigned int bk_id;
    unsigned int bEnableMultiOnlineSensor;
    unsigned int bEnableImageStitching;
    unsigned int bEnableInsertPicture;
    unsigned int bEnableRxInputBufmultiplex;
    unsigned int bEnableAOVmode;
    void *ispCtx;
    void *pIspinfo;
	unsigned int *pTotalCpuBufSize;
	unsigned int *pVcuIonBufSize;
	unsigned int need_more_timeout;
};

typedef struct VcsCbTypeEnc
{
    int (*inputbufferDone)(
        void* pPrivateData,
        int   nResult,
        VencInputBuffer   *pInputbuffer);

    int (*checkIsReadyToDoEncode)(
        void* pPrivateData);

	int (*EventHandler)(
		void *pPrivateData,
		VencEventType eEvent,
		unsigned int nData1,
		unsigned int nData2,
		void *pEventData);
} VcsCbTypeEnc;

typedef struct VcsCbTypeSubEnc
{
    int (*checkBitstreamBufIsFull)(
        void* pPrivateData);

    int (*updateEncodeParamImmediately)(
        void* pPrivateData,
        VcsChannelRegConf *pRegConf,
        VencInputBuffer   *pInputbuffer);

    int (*encodeDone)(
        void* pPrivateData,
        EncodeDoneInfo* pEncodeDoneInfo);

	int (*checkOnlineTakePictureIsUse)(
		void *pPrivateData);
} VcsCbTypeSubEnc;

VeCoreScheduler* vcsCreate(struct VcsCreateInfo *info);
int vcsInit(VeCoreScheduler* pVcs);
int vcsStart(VeCoreScheduler* pVcs, int bStart);
int vcsDestroy(VeCoreScheduler* pVcs);
int vcsUpdateRegConfRT(VeCoreScheduler* pVcs, VcsChannelRegConf *pRegConf,
                       unsigned char* pReplaceRegConfBuf, unsigned int nReplaceRegConfBufSize);

int vcsUpdateRegConf(VeCoreScheduler* pVcs, VcsUpdateRegConfParam *pRegConfParam);
int vcsSetCallbackEnc(VeCoreScheduler* pVcs, VcsCbTypeEnc* pCallback, void* pPrivateData);

int vcsSetCallbackSubEnc(VeCoreScheduler* pVcs, VcsCbTypeSubEnc* pCallback, void* pPrivateData);

int vcsSetFbm(VeCoreScheduler* pVcs, FrameBufferManager* pFBM);

int vcsSetFrameRegBufSize(VeCoreScheduler* pVcs, unsigned int nInFrameRegBufSize, unsigned int nOutFrameRegBufSize);

int vcsNotifyReadyToEncode(VeCoreScheduler* pVcs);

int vcsDebug_SetupDumpRegInfo(VeCoreScheduler* pVcs, unsigned int nRegInfoDataSize);
int vcsDebug_GetRegInfoData(VeCoreScheduler* pVcs, unsigned int *pDstBuf);

#endif

