/*******************************************************************/
/*                                                                 */
/*                      ADOBE CONFIDENTIAL                         */
/*                   _ _ _ _ _ _ _ _ _ _ _ _ _                     */
/*                                                                 */
/* Copyright 2007 Adobe Systems Incorporated                       */
/* All Rights Reserved.                                            */
/*                                                                 */
/* NOTICE:  All information contained herein is, and remains the   */
/* property of Adobe Systems Incorporated and its suppliers, if    */
/* any.  The intellectual and technical concepts contained         */
/* herein are proprietary to Adobe Systems Incorporated and its    */
/* suppliers and may be covered by U.S. and Foreign Patents,       */
/* patents in process, and are protected by trade secret or        */
/* copyright law.  Dissemination of this information or            */
/* reproduction of this material is strictly forbidden unless      */
/* prior written permission is obtained from Adobe Systems         */
/* Incorporated.                                                   */
/*                                                                 */
/*******************************************************************/

#pragma once
#ifndef SDK_Invert_ProcAmp_H
#define SDK_Invert_ProcAmp_H

#include "SDK_Invert_ProcAmp_Kernel.cl.h"
#include "AEConfig.h"
#include "entry.h"
#include "AEFX_SuiteHelper.h"
#include "PrSDKAESupport.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_EffectGPUSuites.h"
#include "AE_Macros.h"
#include "AEGP_SuiteHandler.h"
#include "String_Utils.h"
#include "Param_Utils.h"
#include "Smart_Utils.h"
#include "AE_GeneralPlug.h"
#include "AEFX_ChannelDepthTpl.h"


#if _WIN32
#include <CL/cl.h>
#define HAS_METAL 0
#else
#include <OpenCL/cl.h>
#define HAS_METAL 1
#include <Metal/Metal.h>
#include "SDK_Invert_ProcAmp_Kernel.metal.h"
#endif
#include <math.h>

#ifdef AE_OS_WIN
	#include <Windows.h>
#endif

#define DESCRIPTION	"\nCopyright 2018 Adobe Systems Incorporated.\rSample Invert ProcAmp effect."

#define NAME			"SDK_Invert_ProcAmp"
#define	MAJOR_VERSION	1
#define	MINOR_VERSION	0
#define	BUG_VERSION		0
#define	STAGE_VERSION	PF_Stage_DEVELOP
#define	BUILD_VERSION	1


enum {
	ALPHAOUTLINE_INPUT = 0,
	ALPHAOUTLINE_OUTLINES,
	ALPHAOUTLINE_SIZE,
	ALPHAOUTLINE_DECAY,
	//ALPHAOUTLINE_TRANSFORM_POSITION,
	ALPHAOUTLINE_OUTLINEPROPERTIES_TOPIC_START,
	ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURPALETTE,
	ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURSEED,
	ALPHAOUTLINE_ALLOUTLINESTOPICSTART,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEONE_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETWO_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETHREE_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFOUR_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFIVE_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESIX_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESEVEN_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEEIGHT_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINENINE_COLOUR,
	ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETEN_COLOUR,
	ALPHAOUTLINE_ALLOUTLINESTOPICEND,
	ALPHAOUTLINE_OUTLINEPROPERTIES_TOPIC_END,
	ALPHAOUTLINE_NUM_PARAMS
};

struct RGB {
    int red;
    int green;
    int blue;
};


#define	BRIGHTNESS_MIN_VALUE		-100
#define	BRIGHTNESS_MAX_VALUE		100
#define	BRIGHTNESS_MIN_SLIDER		-100
#define	BRIGHTNESS_MAX_SLIDER		100
#define	BRIGHTNESS_DFLT				5

#define	CONTRAST_MIN_VALUE			0
#define	CONTRAST_MAX_VALUE			200
#define	CONTRAST_MIN_SLIDER			0
#define	CONTRAST_MAX_SLIDER			200
#define	CONTRAST_DFLT				100

#define	HUE_DFLT					0

#define	SATURATION_MIN_VALUE		0
#define	SATURATION_MAX_VALUE		200
#define	SATURATION_MIN_SLIDER		0
#define	SATURATION_MAX_SLIDER		200
#define	SATURATION_DFLT				100

typedef struct AlphaOutlineInfo {
	SPBasicSuite* test;
	PF_FpLong	thicknessDecay, outlineOneThickness, outlineOneCompletion, outlineTwoThickness, outlineTwoCompletion, outlineThreeThickness, outlineThreeCompletion, outlineFourThickness, outlineFourCompletion, outlineFiveThickness, outlineFiveCompletion, outlineOneStart, outlineOneEnd, outlineOneOffset, outlineTwoStart, outlineTwoEnd, outlineTwoOffset, outlineThreeStart, outlineThreeEnd, outlineThreeOffset, outlineFourStart, outlineFourEnd, outlineFourOffset, outlineFiveStart, outlineFiveEnd, outlineFiveOffset;
	int			numOutlines, animationEnabledInt, animationStagger, outlineOneEnabledInt, outlineOneTypeInt, outlineTwoEnabledInt, outlineTwoTypeInt, outlineThreeEnabledInt, outlineThreeTypeInt, outlineFourEnabledInt, outlineFourTypeInt, outlineFiveEnabledInt, outlineFiveTypeInt, posX, posY, rotation;
	PF_Pixel	outlineColourOne, outlineColourTwo, outlineColourThree, outlineColourFour, outlineColourFive;
	int width, height;
	PF_Fixed	x_offFi;
	PF_Fixed	y_offFi;
	PF_Fixed	blend_valFi;
	PF_ProgPtr	ref;
	PF_SampPB	samp_pb;
	PF_InData	in_data;
	PF_Boolean	no_opB;
} AlphaOutlineInfo, * AlphaOutlineInfoP, ** AlphaOutlineInfoH;

extern "C" {

	DllExport 
	PF_Err
	EffectMain (	
		PF_Cmd			cmd,
		PF_InData		*in_data,
		PF_OutData		*out_data,
		PF_ParamDef		*params[],
		PF_LayerDef		*output,
		void			*extra);

}

#if HAS_METAL
	/*
	 ** Plugins must not rely on a host autorelease pool.
	 ** Create a pool if autorelease is used, or Cocoa convention calls, such as Metal, might internally autorelease.
	 */
	struct ScopedAutoreleasePool
	{
		ScopedAutoreleasePool()
		:  mPool([[NSAutoreleasePool alloc] init])
		{
		}
	
		~ScopedAutoreleasePool()
		{
			[mPool release];
		}
	
		NSAutoreleasePool *mPool;
	};
#endif 


#endif // SDK_Invert_ProcAmp_H
