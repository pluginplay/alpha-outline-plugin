/*******************************************************************/
/*                                                                 */
/*                      ADOBE CONFIDENTIAL                         */
/*                   _ _ _ _ _ _ _ _ _ _ _ _ _                     */
/*                                                                 */
/* Copyright 2007-2018 Adobe Systems Incorporated                  */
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

/*
	SDK_Invert_ProcAmp.cpp
	
	A simple Invert ProcAmp effect. This effect adds color invert and ProcAmp to the layer.
	
	Revision History
		
	Version		Change													Engineer	Date
	=======		======													========	======
	1.0			created													ykuang		09/10/2018

*/

#include <iostream>
#include <fstream>
#include <vector>
#include <random>
#include <string>
using namespace std;

typedef unsigned char		u_char;
typedef unsigned short		u_short;
typedef unsigned short		u_int16;
typedef unsigned long		u_long;
typedef short int			int16;
#define PF_TABLE_BITS	12
#define PF_TABLE_SZ_16	4096

#define PF_DEEP_COLOR_AWARE 1	// make sure we get 16bpc pixels; 
// AE_Effect.h checks for this.

#if HAS_CUDA
	#include <cuda_runtime.h>
	// SDK_Invert_ProcAmp.h defines these and are needed whereas the cuda_runtime ones are not.
	#undef MAJOR_VERSION
	#undef MINOR_VERSION
#endif

#include "SDK_Invert_ProcAmp.h"


int globalSeed = 0;
const int VECTOR_SIZE = 999;
const int ARRAY_SIZE = 10;

PF_Pixel vectorOfArrays[VECTOR_SIZE][ARRAY_SIZE];

inline PF_Err CL2Err(cl_int cl_result) {
	if (cl_result == CL_SUCCESS) {
		return PF_Err_NONE;
	} else {
		// set a breakpoint here to pick up OpenCL errors.
		return PF_Err_INTERNAL_STRUCT_DAMAGED;
	}
}

#define CL_ERR(FUNC) ERR(CL2Err(FUNC))


//  CUDA kernel; see SDK_Invert_ProcAmp.cu.


extern void SolidOutline(
	float const *src,
	float *dst,
	int size,
	float rColour,
	float gColour,
	float bColour,
	int	  offsetX,
	int	  offsetY,
	unsigned int srcPitch,
	unsigned int dstPitch,
	int is16f,
	unsigned int width,
	unsigned int height);

extern void InOut(
	float const* src,
	float* dst,
	unsigned int srcPitch,
	unsigned int dstPitch,
	int is16f,
	unsigned int width,
	unsigned int height);

typedef struct
{
	int mSrcPitch;
	int mDstPitch;
	int m16f;
	int mWidth;
	int mHeight;
	float exposure;
} InvertColorParams;


typedef struct
{
	int numOutlines;
	bool outlineOneEnabled;
	bool outlineTwoEnabled;
	bool outlineThreeEnabled;
	bool outlineFourEnabled;
	bool outlineFiveEnabled;
	bool outlineSixEnabled;
	bool outlineSevenEnabled;
	bool outlineEightEnabled;
	bool outlineNineEnabled;
	bool outlineTenEnabled;
	int sizeOne;
    int sizeTwo;
    int sizeThree;
    int sizeFour;
    int sizeFive;
    int sizeSix;
    int sizeSeven;
    int sizeEight;
    int sizeNine;
    int sizeTen;
	float decay;
    int positionX, positionY;
	float rColourOne;
	float gColourOne;
	float bColourOne;
	float rColourTwo;
	float gColourTwo;
	float bColourTwo;
	float rColourThree;
	float gColourThree;
	float bColourThree;
	float rColourFour;
	float gColourFour;
	float bColourFour;
	float rColourFive;
	float gColourFive;
	float bColourFive;
	float rColourSix;
	float gColourSix;
	float bColourSix;
	float rColourSeven;
	float gColourSeven;
	float bColourSeven;
	float rColourEight;
	float gColourEight;
	float bColourEight;
	float rColourNine;
	float gColourNine;
	float bColourNine;
	float rColourTen;
	float gColourTen;
	float bColourTen;
	int mSrcPitch;
	int mDstPitch;
	int m16f;
	int mWidth;
	int mHeight;
} ProcAmp2ParamsMaster;

// for metal
typedef struct
{
	int size;
	float rColour;
	float gColour;
	float bColour;
    int positionX;
    int positionY;
	int mSrcPitch;
	int mDstPitch;
	int m16f;
	int mWidth;
	int mHeight;
} ProcAmp2Params;

int getRandomValue() {
	// Create a random number generator
	static std::random_device rd;
	static std::mt19937 gen(rd());
	static std::uniform_int_distribution<int> distribution(0, 255);

	// Generate and return a random value
	return distribution(gen);
}

static PF_Err 
About (	
	PF_InData		*in_data,
	PF_OutData		*out_data,
	PF_ParamDef		*params[],
	PF_LayerDef		*output )
{
	PF_SPRINTF(	out_data->return_msg, 
				"%s, v%d.%d\r%s",
				NAME, 
				MAJOR_VERSION, 
				MINOR_VERSION, 
				DESCRIPTION);

	return PF_Err_NONE;
}

static PF_Err 
GlobalSetup (
	PF_InData		*in_dataP,
	PF_OutData		*out_data,
	PF_ParamDef		*params[],
	PF_LayerDef		*output )
{
	PF_Err	err				= PF_Err_NONE;

    for (int i = 0; i < VECTOR_SIZE; i++) {
        for (int j = 0; j < ARRAY_SIZE; j++) {
            vectorOfArrays[i][j].red = getRandomValue();
            vectorOfArrays[i][j].green = getRandomValue();
            vectorOfArrays[i][j].blue = getRandomValue();
        }
    }

	out_data->my_version	= PF_VERSION(	MAJOR_VERSION, 
											MINOR_VERSION,
											BUG_VERSION, 
											STAGE_VERSION, 
											BUILD_VERSION);
	
	out_data->out_flags		=	PF_OutFlag_PIX_INDEPENDENT	|
								PF_OutFlag_DEEP_COLOR_AWARE;

	out_data->out_flags2	=	PF_OutFlag2_FLOAT_COLOR_AWARE	|
								PF_OutFlag2_SUPPORTS_SMART_RENDER	|
								PF_OutFlag2_SUPPORTS_THREADED_RENDERING;

	// For Premiere - declare supported pixel formats
	if (in_dataP->appl_id == 'PrMr'){

		AEFX_SuiteScoper<PF_PixelFormatSuite1> pixelFormatSuite = 
			AEFX_SuiteScoper<PF_PixelFormatSuite1>(	in_dataP,
													kPFPixelFormatSuite,
													kPFPixelFormatSuiteVersion1,
													out_data);

		//	Add the pixel formats we support in order of preference.
		(*pixelFormatSuite->ClearSupportedPixelFormats)(in_dataP->effect_ref);	
		(*pixelFormatSuite->AddSupportedPixelFormat)(
														in_dataP->effect_ref,
														PrPixelFormat_VUYA_4444_32f);
	} else {
		out_data->out_flags2 |= PF_OutFlag2_SUPPORTS_GPU_RENDER_F32;
	}

	return err;
}

static PF_Err 
ParamsSetup (
	PF_InData		*in_data,
	PF_OutData		*out_data,
	PF_ParamDef		*params[],
	PF_LayerDef		*output)
{
	PF_Err			err = PF_Err_NONE;
	PF_ParamDef		def;
	
	AEFX_CLR_STRUCT(def);

	PF_ADD_SLIDER("Outlines", 0, 10, 0, 10, 10, ALPHAOUTLINE_OUTLINES);

	/*PF_ADD_FLOAT_SLIDERX("Outlines", 
							0, 
							10, 
							0, 
							10, 
							10,
							PF_Precision_INTEGER,
							0,
							0,
		ALPHAOUTLINE_OUTLINES);*/

	AEFX_CLR_STRUCT(def);

	PF_ADD_FLOAT_SLIDERX("Size",
		0,
		150,
		0,
		150,
		15,
		PF_Precision_INTEGER,
		0,
		0,
		ALPHAOUTLINE_SIZE);

	AEFX_CLR_STRUCT(def);

	PF_ADD_FLOAT_SLIDERX("Decay",
		-100,
		100,
		-100,
		100,
		0,
		PF_Precision_INTEGER,
		0,
		0,
		ALPHAOUTLINE_DECAY);


	//AEFX_CLR_STRUCT(def);
	
	//PF_ADD_POINT("Offset", 0, 0, 0, ALPHAOUTLINE_TRANSFORM_POSITION);


	AEFX_CLR_STRUCT(def);

	PF_ADD_TOPIC("Colors", ALPHAOUTLINE_OUTLINEPROPERTIES_TOPIC_START);

	AEFX_CLR_STRUCT(def);

	PF_ADD_CHECKBOXX("Random Color", TRUE, PF_ParamFlag_SUPERVISE, ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURPALETTE);

	PF_ADD_SLIDER("Random Color Seed",
		0,
		999,
		0,
		999,
		9,
		ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURSEED);

	AEFX_CLR_STRUCT(def);

	PF_ADD_TOPIC("Outlines", ALPHAOUTLINE_ALLOUTLINESTOPICSTART);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 1", 255, 0, 0, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEONE_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 2", 255, 255, 0, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETWO_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 3", 255, 0, 255, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETHREE_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 4", 0, 255, 0, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFOUR_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 5", 0, 255, 255, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFIVE_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 6", 0, 0, 255, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESIX_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 7", 255, 0, 0, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESEVEN_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 8", 255, 255, 0, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEEIGHT_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 9", 255, 0, 255, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINENINE_COLOUR);

	AEFX_CLR_STRUCT(def);

	PF_ADD_COLOR("Color 10", 0, 255, 0, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETEN_COLOUR);

	PF_END_TOPIC(ALPHAOUTLINE_OUTLINEPROPERTIES_TOPIC_END);


	PF_END_TOPIC(ALPHAOUTLINE_ALLOUTLINESTOPICEND);

	out_data->num_params = ALPHAOUTLINE_NUM_PARAMS;

	return err;
}

#if HAS_METAL
	PF_Err NSError2PFErr(NSError *inError)
	{
		if (inError)
		{
			return PF_Err_INTERNAL_STRUCT_DAMAGED;  //For debugging, uncomment above line and set breakpoint here
		}
		return PF_Err_NONE;
	}
#endif //HAS_METAL


// GPU data initialized at GPU setup and used during render.
struct OpenCLGPUData
{
	cl_kernel solid_kernel;
	cl_kernel inout_kernel;
};

#if HAS_METAL
	struct MetalGPUData
	{
		id<MTLComputePipelineState>solid_pipeline;
        id<MTLComputePipelineState>solid_pipelineTwo;
        id<MTLComputePipelineState>solid_pipelineThree;
        id<MTLComputePipelineState>solid_pipelineFour;
        id<MTLComputePipelineState>solid_pipelineFive;
        id<MTLComputePipelineState>solid_pipelineSix;
        id<MTLComputePipelineState>solid_pipelineSeven;
        id<MTLComputePipelineState>solid_pipelineEight;
        id<MTLComputePipelineState>solid_pipelineNine;
        id<MTLComputePipelineState>solid_pipelineTen;
	};
#endif




	static PF_Err
		GenerateGradient32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);




		return err;
	}

	static PF_Err
		GenerateBlackWorld8(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel* inP,
			PF_Pixel* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		if (inP->alpha == 0) {
			outP->red = 0.0;
			outP->green = 0.0;
			outP->blue = 0.0;
			outP->alpha = 255;
		}
		else {
			outP->red = inP->red;
			outP->green = inP->green;
			outP->blue = inP->blue;
			outP->alpha = inP->alpha;
		}


		return err;
	}

	static PF_Err
		GenerateBlackWorld16(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel16* inP,
			PF_Pixel16* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		if (inP->alpha == 0) {
			outP->red = 0.0;
			outP->green = 0.0;
			outP->blue = 0.0;
			outP->alpha = 32768;
		}
		else {
			outP->red = inP->red;
			outP->green = inP->green;
			outP->blue = inP->blue;
			outP->alpha = inP->alpha;
		}


		return err;
	}

	static PF_Err
		GenerateBlackWorld32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		if (inP->alpha == 0) {
			outP->red = 0.0;
			outP->green = 0.0;
			outP->blue = 0.0;
			outP->alpha = 1.0;
		}
		else {
			outP->red = inP->red;
			outP->green = inP->green;
			outP->blue = inP->blue;
			outP->alpha = inP->alpha;
		}


		return err;
	}

	static PF_Err
		IterateFloat(
			PF_InData* in_data,
			long				progress_base,
			long				progress_final,
			PF_EffectWorld* src,
			void* refcon,
			PF_Err(*pix_fn)(void* refcon, A_long x, A_long y, PF_PixelFloat* in, PF_PixelFloat* out),
			PF_EffectWorld* dst)
	{
		PF_Err	err = PF_Err_NONE;
		char* localSrc, * localDst;
		localSrc = reinterpret_cast<char*>(src->data);
		localDst = reinterpret_cast<char*>(dst->data);

		for (int y = progress_base; y < progress_final; y++)
		{
			for (int x = 0; x < src->width; x++)
			{
				pix_fn(refcon,
					static_cast<A_long> (x),
					static_cast<A_long> (y),
					reinterpret_cast<PF_PixelFloat*>(localSrc),
					reinterpret_cast<PF_PixelFloat*>(localDst));
				localSrc += 16;
				localDst += 16;
			}
			localSrc += (src->rowbytes - src->width * 16);
			localDst += (dst->rowbytes - src->width * 16);
		}

		return err;
	}

	int distanceToCenter(int x, int y, int w, int h) {
		int x1 = x;
		int x2 = int(float(w) / 2.0);
		int y1 = y;
		int y2 = int(float(h) / 2.0);

		int d = sqrt(pow(float((x2 - x1)), 2.0) + pow(float((y2 - y1)), 2.0));
		return abs(d);
	}

	static PF_Err
		OutlineOneFunc32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel32 samplePixel;
		int neightborMatchCounter = 0;

		PF_FpLong decays[5] = { 1.4, 1.2, 1, .45, .2 };
		PF_FpLong decaysTwo[5] = { .2, .45, 1, 1.2, 1.4 };

		int outlineOneThickness;
		int outlineTwoThickness;
		int outlineThreeThickness;
		int outlineFourThickness;
		int outlineFiveThickness;

		if (ziP->thicknessDecay > 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decays[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decays[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decays[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decays[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decays[4] * (ziP->thicknessDecay * .01));
		}
		else if (ziP->thicknessDecay < 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decaysTwo[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decaysTwo[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decaysTwo[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decaysTwo[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decaysTwo[4] * (ziP->thicknessDecay * .01));
		}
		else {
			outlineOneThickness = ziP->outlineOneThickness;
			outlineTwoThickness = ziP->outlineTwoThickness;
			outlineThreeThickness = ziP->outlineThreeThickness;
			outlineFourThickness = ziP->outlineFourThickness;
			outlineFiveThickness = ziP->outlineFiveThickness;
		}

		int outlineOneType = 1;
		int outlineTwoType = 1;
		int outlineThreeType = 1;
		int outlineFourType = 1;
		int outlineFiveType = 1;

		PF_Pixel32 outlineOneColour, outlineTwoColour, outlineThreeColour, outlineFourColour, outlineFiveColour;

		outlineOneColour.red = ziP->outlineColourOne.red * .00392;
		outlineOneColour.green = ziP->outlineColourOne.green * .00392;
		outlineOneColour.blue = ziP->outlineColourOne.blue * .00392;
		outlineOneColour.alpha = 1.0;

		outlineTwoColour.red = ziP->outlineColourTwo.red * .00392;
		outlineTwoColour.green = ziP->outlineColourTwo.green * .00392;
		outlineTwoColour.blue = ziP->outlineColourTwo.blue * .00392;
		outlineTwoColour.alpha = 1.0;

		outlineThreeColour.red = ziP->outlineColourThree.red * .00392;
		outlineThreeColour.green = ziP->outlineColourThree.green * .00392;
		outlineThreeColour.blue = ziP->outlineColourThree.blue * .00392;
		outlineThreeColour.alpha = 1.0;

		outlineFourColour.red = ziP->outlineColourFour.red * .00392;
		outlineFourColour.green = ziP->outlineColourFour.green * .00392;
		outlineFourColour.blue = ziP->outlineColourFour.blue * .00392;
		outlineFourColour.alpha = 1.0;

		outlineFiveColour.red = ziP->outlineColourFive.red * .00392;
		outlineFiveColour.green = ziP->outlineColourFive.green * .00392;
		outlineFiveColour.blue = ziP->outlineColourFive.blue * .00392;
		outlineFiveColour.alpha = 1.0;

		PF_Pixel32 gradientColourOne, gradientColourTwo;
		bool rightBool, leftBool, topBool, botBool = FALSE;
		PF_FpLong multiplier = 1.0 / float(ziP->width);
		PF_FpLong rDiff;
		PF_FpLong gDiff;
		PF_FpLong bDiff;

		bool keepSearching = true;
		int halfHeight = int(float(ziP->width / 2) + outlineOneThickness);

		if (outlineOneType == 3) {

		}
		else {
		
		}

		if (inP->alpha == 0) {
			// checking bottom right neighbour
			ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
				INT2FIX(xL + outlineOneThickness),
				INT2FIX(yL + (outlineOneThickness)),
				&ziP->samp_pb,
				&samplePixel));
			if (samplePixel.alpha > 0) {
				keepSearching = false;
				if (outlineOneType == 1) {
					outP->red = outlineOneColour.red;
					outP->green = outlineOneColour.green;
					outP->blue = outlineOneColour.blue;
					outP->alpha = 1.0;
				}
				else if (outlineOneType == 2) {
					outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
					outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
					outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
					outP->alpha = 1.0;
				}
				else {
					if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
						outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->alpha = 1.0;
					}
					else {
						outP->red = gradientColourTwo.red;
						outP->green = gradientColourTwo.green;
						outP->blue = gradientColourTwo.blue;
						outP->alpha = 1.0;
					}
				}

			}

			if (keepSearching) {
				// checking upper left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness)),
					INT2FIX(yL - (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineOneType == 1) {
						outP->red = outlineOneColour.red;
						outP->green = outlineOneColour.green;
						outP->blue = outlineOneColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineOneType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
				}
			}

			if (keepSearching) {
				// checking upper right neigbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness)),
					INT2FIX(yL - (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineOneType == 1) {
						outP->red = outlineOneColour.red;
						outP->green = outlineOneColour.green;
						outP->blue = outlineOneColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineOneType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
				}
			}


			if (keepSearching) {
				// [602, 832]
				// checking bottom left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (sqrt(pow(double(outlineOneThickness), 2.0) + pow(double(outlineOneThickness), 2.0)))),
					INT2FIX(yL + (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineOneType == 1) {
						outP->red = outlineOneColour.red;
						outP->green = outlineOneColour.green;
						outP->blue = outlineOneColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineOneType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
				}
			}


			if (keepSearching) {
				// right neighbor
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineOneType == 1) {
						outP->red = outlineOneColour.red;
						outP->green = outlineOneColour.green;
						outP->blue = outlineOneColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineOneType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
				}

			}

			if (keepSearching) {
				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness)),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineOneType == 1) {
						outP->red = outlineOneColour.red;
						outP->green = outlineOneColour.green;
						outP->blue = outlineOneColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineOneType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
				}
			}

			if (keepSearching) {
				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL - (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineOneType == 1) {
						outP->red = outlineOneColour.red;
						outP->green = outlineOneColour.green;
						outP->blue = outlineOneColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineOneType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
				}
			}


			if (keepSearching) {
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL + (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineOneType == 1) {
						outP->red = outlineOneColour.red;
						outP->green = outlineOneColour.green;
						outP->blue = outlineOneColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineOneType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
				}
			}

			if (keepSearching == true) {
				outP->red = 0.0;
				outP->green = 0.0;
				outP->blue = 0.0;
				outP->alpha = 0.0;
			}

		}
		else {
			if (outlineOneType == 1) {
				outP->red = outlineOneColour.red;
				outP->green = outlineOneColour.green;
				outP->blue = outlineOneColour.blue;
				outP->alpha = 1.0;
			}
			else if (outlineOneType == 2) {
				outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
				outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
				outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
				outP->alpha = 1.0;
			}
			else {
				if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
					outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->alpha = 1.0;
				}
				else {
					outP->red = gradientColourTwo.red;
					outP->green = gradientColourTwo.green;
					outP->blue = gradientColourTwo.blue;
					outP->alpha = 1.0;
				}
			}
		}


		return err;
	}

	static PF_Err
		OutlineTwoFunc32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel32 samplePixel;
		int neightborMatchCounter = 0;

		PF_FpLong decays[5] = { 1.4, 1.2, 1, .45, .2 };
		PF_FpLong decaysTwo[5] = { .2, .45, 1, 1.2, 1.4 };

		int outlineOneThickness;
		int outlineTwoThickness;
		int outlineThreeThickness;
		int outlineFourThickness;
		int outlineFiveThickness;

		if (ziP->thicknessDecay > 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decays[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decays[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decays[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decays[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decays[4] * (ziP->thicknessDecay * .01));
		}
		else if (ziP->thicknessDecay < 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decaysTwo[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decaysTwo[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decaysTwo[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decaysTwo[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decaysTwo[4] * (ziP->thicknessDecay * .01));
		}
		else {
			outlineOneThickness = ziP->outlineOneThickness;
			outlineTwoThickness = ziP->outlineTwoThickness;
			outlineThreeThickness = ziP->outlineThreeThickness;
			outlineFourThickness = ziP->outlineFourThickness;
			outlineFiveThickness = ziP->outlineFiveThickness;
		}

		int outlineOneType = ziP->outlineOneTypeInt;
		int outlineTwoType = ziP->outlineTwoTypeInt;
		int outlineThreeType = ziP->outlineThreeTypeInt;
		int outlineFourType = ziP->outlineFourTypeInt;
		int outlineFiveType = ziP->outlineFiveTypeInt;

		PF_Pixel32 outlineOneColour, outlineTwoColour, outlineThreeColour, outlineFourColour, outlineFiveColour;

		outlineOneColour.red = ziP->outlineColourOne.red * .00392;
		outlineOneColour.green = ziP->outlineColourOne.green * .00392;
		outlineOneColour.blue = ziP->outlineColourOne.blue * .00392;
		outlineOneColour.alpha = 1.0;

		outlineTwoColour.red = ziP->outlineColourTwo.red * .00392;
		outlineTwoColour.green = ziP->outlineColourTwo.green * .00392;
		outlineTwoColour.blue = ziP->outlineColourTwo.blue * .00392;
		outlineTwoColour.alpha = 1.0;

		outlineThreeColour.red = ziP->outlineColourThree.red * .00392;
		outlineThreeColour.green = ziP->outlineColourThree.green * .00392;
		outlineThreeColour.blue = ziP->outlineColourThree.blue * .00392;
		outlineThreeColour.alpha = 1.0;

		outlineFourColour.red = ziP->outlineColourFour.red * .00392;
		outlineFourColour.green = ziP->outlineColourFour.green * .00392;
		outlineFourColour.blue = ziP->outlineColourFour.blue * .00392;
		outlineFourColour.alpha = 1.0;

		outlineFiveColour.red = ziP->outlineColourFive.red * .00392;
		outlineFiveColour.green = ziP->outlineColourFive.green * .00392;
		outlineFiveColour.blue = ziP->outlineColourFive.blue * .00392;
		outlineFiveColour.alpha = 1.0;

		PF_Pixel32 gradientColourOne, gradientColourTwo;

		bool rightBool, leftBool, topBool, botBool = FALSE;
		PF_FpLong multiplier = 1.0 / float(ziP->width);
		PF_FpLong rDiff = gradientColourTwo.red - gradientColourOne.red;
		PF_FpLong gDiff = gradientColourTwo.green - gradientColourOne.green;
		PF_FpLong bDiff = gradientColourTwo.blue - gradientColourOne.blue;

		bool keepSearching = true;
		int halfHeight = int(float(ziP->width / 2) + outlineOneThickness + outlineTwoThickness);

		if (inP->alpha == 0) {
			// checking right neighbour

			ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
				INT2FIX(xL + (outlineOneThickness + outlineTwoThickness)),
				INT2FIX(yL + (outlineOneThickness + outlineTwoThickness)),
				&ziP->samp_pb,
				&samplePixel));
			if (samplePixel.alpha > 0) {
				if (outlineTwoType == 1) {
					outP->red = outlineTwoColour.red;
					outP->green = outlineTwoColour.green;
					outP->blue = outlineTwoColour.blue;
					outP->alpha = 1.0;
				}
				else if (outlineTwoType == 2) {
					outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
					outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
					outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
					outP->alpha = 1.0;
				}
				else {
					if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
						outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->alpha = 1.0;
					}
					else {
						outP->red = gradientColourTwo.red;
						outP->green = gradientColourTwo.green;
						outP->blue = gradientColourTwo.blue;
						outP->alpha = 1.0;
					}
				}
				keepSearching = false;
			}

			if (keepSearching) {
				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineTwoType == 1) {
						outP->red = outlineTwoColour.red;
						outP->green = outlineTwoColour.green;
						outP->blue = outlineTwoColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineTwoType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineTwoType == 1) {
						outP->red = outlineTwoColour.red;
						outP->green = outlineTwoColour.green;
						outP->blue = outlineTwoColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineTwoType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineTwoType == 1) {
						outP->red = outlineTwoColour.red;
						outP->green = outlineTwoColour.green;
						outP->blue = outlineTwoColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineTwoType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineTwoType == 1) {
						outP->red = outlineTwoColour.red;
						outP->green = outlineTwoColour.green;
						outP->blue = outlineTwoColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineTwoType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineTwoType == 1) {
						outP->red = outlineTwoColour.red;
						outP->green = outlineTwoColour.green;
						outP->blue = outlineTwoColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineTwoType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineTwoType == 1) {
						outP->red = outlineTwoColour.red;
						outP->green = outlineTwoColour.green;
						outP->blue = outlineTwoColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineTwoType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineTwoType == 1) {
						outP->red = outlineTwoColour.red;
						outP->green = outlineTwoColour.green;
						outP->blue = outlineTwoColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineTwoType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching == true) {
				outP->red = 0.0;
				outP->green = 0.0;
				outP->blue = 0.0;
				outP->alpha = 0.0;
			}
		}

		else {
			if (outlineTwoType == 1) {
				outP->red = outlineTwoColour.red;
				outP->green = outlineTwoColour.green;
				outP->blue = outlineTwoColour.blue;
				outP->alpha = 1.0;
			}
			else if (outlineTwoType == 2) {
				outP->red = gradientColourTwo.red + rDiff * (multiplier * float(xL));
				outP->green = gradientColourTwo.green + gDiff * (multiplier * float(xL));
				outP->blue = gradientColourTwo.blue + bDiff * (multiplier * float(xL));
				outP->alpha = 1.0;
			}
			else {
				if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
					outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->alpha = 1.0;
				}
				else {
					outP->red = gradientColourTwo.red;
					outP->green = gradientColourTwo.green;
					outP->blue = gradientColourTwo.blue;
					outP->alpha = 1.0;
				}
			}
		}


		return err;
	}

	static PF_Err
		OutlineThreeFunc32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel32 samplePixel;
		int neightborMatchCounter = 0;

		PF_FpLong decays[5] = { 1.4, 1.2, 1, .45, .2 };
		PF_FpLong decaysTwo[5] = { .2, .45, 1, 1.2, 1.4 };

		int outlineOneThickness;
		int outlineTwoThickness;
		int outlineThreeThickness;
		int outlineFourThickness;
		int outlineFiveThickness;

		if (ziP->thicknessDecay > 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decays[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decays[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decays[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decays[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decays[4] * (ziP->thicknessDecay * .01));
		}
		else if (ziP->thicknessDecay < 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decaysTwo[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decaysTwo[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decaysTwo[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decaysTwo[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decaysTwo[4] * (ziP->thicknessDecay * .01));
		}
		else {
			outlineOneThickness = ziP->outlineOneThickness;
			outlineTwoThickness = ziP->outlineTwoThickness;
			outlineThreeThickness = ziP->outlineThreeThickness;
			outlineFourThickness = ziP->outlineFourThickness;
			outlineFiveThickness = ziP->outlineFiveThickness;
		}

		int outlineOneType = ziP->outlineOneTypeInt;
		int outlineTwoType = ziP->outlineTwoTypeInt;
		int outlineThreeType = ziP->outlineThreeTypeInt;
		int outlineFourType = ziP->outlineFourTypeInt;
		int outlineFiveType = ziP->outlineFiveTypeInt;

		PF_Pixel32 outlineOneColour, outlineTwoColour, outlineThreeColour, outlineFourColour, outlineFiveColour;

		outlineOneColour.red = ziP->outlineColourOne.red * .00392;
		outlineOneColour.green = ziP->outlineColourOne.green * .00392;
		outlineOneColour.blue = ziP->outlineColourOne.blue * .00392;
		outlineOneColour.alpha = 1.0;

		outlineTwoColour.red = ziP->outlineColourTwo.red * .00392;
		outlineTwoColour.green = ziP->outlineColourTwo.green * .00392;
		outlineTwoColour.blue = ziP->outlineColourTwo.blue * .00392;
		outlineTwoColour.alpha = 1.0;

		outlineThreeColour.red = ziP->outlineColourThree.red * .00392;
		outlineThreeColour.green = ziP->outlineColourThree.green * .00392;
		outlineThreeColour.blue = ziP->outlineColourThree.blue * .00392;
		outlineThreeColour.alpha = 1.0;

		outlineFourColour.red = ziP->outlineColourFour.red * .00392;
		outlineFourColour.green = ziP->outlineColourFour.green * .00392;
		outlineFourColour.blue = ziP->outlineColourFour.blue * .00392;
		outlineFourColour.alpha = 1.0;

		outlineFiveColour.red = ziP->outlineColourFive.red * .00392;
		outlineFiveColour.green = ziP->outlineColourFive.green * .00392;
		outlineFiveColour.blue = ziP->outlineColourFive.blue * .00392;
		outlineFiveColour.alpha = 1.0;

		PF_Pixel32 gradientColourOne, gradientColourTwo;

		
		bool rightBool, leftBool, topBool, botBool = FALSE;
		PF_FpLong multiplier = 1.0 / float(ziP->width);
		PF_FpLong rDiff = gradientColourTwo.red - gradientColourOne.red;
		PF_FpLong gDiff = gradientColourTwo.green - gradientColourOne.green;
		PF_FpLong bDiff = gradientColourTwo.blue - gradientColourOne.blue;

		bool keepSearching = true;
		int halfHeight = int(float(ziP->width / 2) + outlineOneThickness + outlineTwoThickness + outlineThreeThickness);

		if (inP->alpha == 0) {
			// checking right neighbour

			ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
				INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness),
				INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
				&ziP->samp_pb,
				&samplePixel));
			if (samplePixel.alpha > 0) {
				if (outlineThreeType == 1) {
					outP->red = outlineThreeColour.red;
					outP->green = outlineThreeColour.green;
					outP->blue = outlineThreeColour.blue;
					outP->alpha = 1.0;
				}
				else if (outlineThreeType == 2) {
					outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
					outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
					outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
					outP->alpha = 1.0;
				}
				else {
					if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
						outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->alpha = 1.0;
					}
					else {
						outP->red = gradientColourTwo.red;
						outP->green = gradientColourTwo.green;
						outP->blue = gradientColourTwo.blue;
						outP->alpha = 1.0;
					}
				}
				keepSearching = false;
			}

			if (keepSearching) {
				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineThreeType == 1) {
						outP->red = outlineThreeColour.red;
						outP->green = outlineThreeColour.green;
						outP->blue = outlineThreeColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineThreeType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineThreeType == 1) {
						outP->red = outlineThreeColour.red;
						outP->green = outlineThreeColour.green;
						outP->blue = outlineThreeColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineThreeType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineThreeType == 1) {
						outP->red = outlineThreeColour.red;
						outP->green = outlineThreeColour.green;
						outP->blue = outlineThreeColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineThreeType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineThreeType == 1) {
						outP->red = outlineThreeColour.red;
						outP->green = outlineThreeColour.green;
						outP->blue = outlineThreeColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineThreeType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineThreeType == 1) {
						outP->red = outlineThreeColour.red;
						outP->green = outlineThreeColour.green;
						outP->blue = outlineThreeColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineThreeType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					keepSearching = false;
					if (outlineThreeType == 1) {
						outP->red = outlineThreeColour.red;
						outP->green = outlineThreeColour.green;
						outP->blue = outlineThreeColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineThreeType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;

				}
			}

			if (keepSearching) {
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineThreeType == 1) {
						outP->red = outlineThreeColour.red;
						outP->green = outlineThreeColour.green;
						outP->blue = outlineThreeColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineThreeType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}

			}

			if (keepSearching == true) {
				outP->red = 0.0;
				outP->green = 0.0;
				outP->blue = 0.0;
				outP->alpha = 0.0;
			}
		}

		else {
			if (outlineThreeType == 1) {
				outP->red = outlineThreeColour.red;
				outP->green = outlineThreeColour.green;
				outP->blue = outlineThreeColour.blue;
				outP->alpha = 1.0;
			}
			else if (outlineThreeType == 2) {
				outP->red = gradientColourTwo.red + rDiff * (multiplier * float(xL));
				outP->green = gradientColourTwo.green + gDiff * (multiplier * float(xL));
				outP->blue = gradientColourTwo.blue + bDiff * (multiplier * float(xL));
				outP->alpha = 1.0;
			}
			else {
				if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
					outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->alpha = 1.0;
				}
				else {
					outP->red = gradientColourTwo.red;
					outP->green = gradientColourTwo.green;
					outP->blue = gradientColourTwo.blue;
					outP->alpha = 1.0;
				}
			}
		}

		return err;
	}

	static PF_Err
		OutlineFourFunc32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel32 samplePixel;
		int neightborMatchCounter = 0;

		PF_FpLong decays[5] = { 1.4, 1.2, 1, .45, .2 };
		PF_FpLong decaysTwo[5] = { .2, .45, 1, 1.2, 1.4 };

		int outlineOneThickness;
		int outlineTwoThickness;
		int outlineThreeThickness;
		int outlineFourThickness;
		int outlineFiveThickness;

		if (ziP->thicknessDecay > 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decays[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decays[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decays[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decays[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decays[4] * (ziP->thicknessDecay * .01));
		}
		else if (ziP->thicknessDecay < 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decaysTwo[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decaysTwo[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decaysTwo[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decaysTwo[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decaysTwo[4] * (ziP->thicknessDecay * .01));
		}
		else {
			outlineOneThickness = ziP->outlineOneThickness;
			outlineTwoThickness = ziP->outlineTwoThickness;
			outlineThreeThickness = ziP->outlineThreeThickness;
			outlineFourThickness = ziP->outlineFourThickness;
			outlineFiveThickness = ziP->outlineFiveThickness;
		}

		int outlineOneType = ziP->outlineOneTypeInt;
		int outlineTwoType = ziP->outlineTwoTypeInt;
		int outlineThreeType = ziP->outlineThreeTypeInt;
		int outlineFourType = ziP->outlineFourTypeInt;
		int outlineFiveType = ziP->outlineFiveTypeInt;

		PF_Pixel32 outlineOneColour, outlineTwoColour, outlineThreeColour, outlineFourColour, outlineFiveColour;

		outlineOneColour.red = ziP->outlineColourOne.red * .00392;
		outlineOneColour.green = ziP->outlineColourOne.green * .00392;
		outlineOneColour.blue = ziP->outlineColourOne.blue * .00392;
		outlineOneColour.alpha = 1.0;

		outlineTwoColour.red = ziP->outlineColourTwo.red * .00392;
		outlineTwoColour.green = ziP->outlineColourTwo.green * .00392;
		outlineTwoColour.blue = ziP->outlineColourTwo.blue * .00392;
		outlineTwoColour.alpha = 1.0;

		outlineThreeColour.red = ziP->outlineColourThree.red * .00392;
		outlineThreeColour.green = ziP->outlineColourThree.green * .00392;
		outlineThreeColour.blue = ziP->outlineColourThree.blue * .00392;
		outlineThreeColour.alpha = 1.0;

		outlineFourColour.red = ziP->outlineColourFour.red * .00392;
		outlineFourColour.green = ziP->outlineColourFour.green * .00392;
		outlineFourColour.blue = ziP->outlineColourFour.blue * .00392;
		outlineFourColour.alpha = 1.0;

		outlineFiveColour.red = ziP->outlineColourFive.red * .00392;
		outlineFiveColour.green = ziP->outlineColourFive.green * .00392;
		outlineFiveColour.blue = ziP->outlineColourFive.blue * .00392;
		outlineFiveColour.alpha = 1.0;

		PF_Pixel32 gradientColourOne, gradientColourTwo;

		bool rightBool, leftBool, topBool, botBool = FALSE;
		PF_FpLong multiplier = 1.0 / float(ziP->width);
		PF_FpLong rDiff = gradientColourTwo.red - gradientColourOne.red;
		PF_FpLong gDiff = gradientColourTwo.green - gradientColourOne.green;
		PF_FpLong bDiff = gradientColourTwo.blue - gradientColourOne.blue;

		bool keepSearching = true;
		int halfHeight = int(float(ziP->width / 2) + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness);

		if (inP->alpha == 0) {
			// checking right neighbour

			ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
				INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness),
				INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
				&ziP->samp_pb,
				&samplePixel));
			if (samplePixel.alpha > 0) {
				if (outlineFourType == 1) {
					outP->red = outlineFourColour.red;
					outP->green = outlineFourColour.green;
					outP->blue = outlineFourColour.blue;
					outP->alpha = 1.0;
				}
				else if (outlineFourType == 2) {
					outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
					outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
					outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
					outP->alpha = 1.0;
				}
				else {
					if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
						outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
						outP->alpha = 1.0;
					}
					else {
						outP->red = gradientColourTwo.red;
						outP->green = gradientColourTwo.green;
						outP->blue = gradientColourTwo.blue;
						outP->alpha = 1.0;
					}
				}
				keepSearching = false;

			}

			if (keepSearching) {
				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFourType == 1) {
						outP->red = outlineFourColour.red;
						outP->green = outlineFourColour.green;
						outP->blue = outlineFourColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFourType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}

			if (keepSearching) {
				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFourType == 1) {
						outP->red = outlineFourColour.red;
						outP->green = outlineFourColour.green;
						outP->blue = outlineFourColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFourType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;
				}
			}
			// [602, 832]
			// 

			if (keepSearching) {
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFourType == 1) {
						outP->red = outlineFourColour.red;
						outP->green = outlineFourColour.green;
						outP->blue = outlineFourColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFourType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;

				}
			}


			if (keepSearching) {
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFourType == 1) {
						outP->red = outlineFourColour.red;
						outP->green = outlineFourColour.green;
						outP->blue = outlineFourColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFourType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;

				}
			}

			if (keepSearching) {
				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFourType == 1) {
						outP->red = outlineFourColour.red;
						outP->green = outlineFourColour.green;
						outP->blue = outlineFourColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFourType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;

				}
			}

			if (keepSearching) {
				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFourType == 1) {
						outP->red = outlineFourColour.red;
						outP->green = outlineFourColour.green;
						outP->blue = outlineFourColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFourType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;

				}
			}
			// [602, 832]
			// 

			if (keepSearching) {
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFourType == 1) {
						outP->red = outlineFourColour.red;
						outP->green = outlineFourColour.green;
						outP->blue = outlineFourColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFourType == 2) {
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;

				}

				if (keepSearching == true) {
					outP->red = 0.0;
					outP->green = 0.0;
					outP->blue = 0.0;
					outP->alpha = 0.0;
				}
			}

		}

		else {
			if (outlineFourType == 1) {
				outP->red = outlineFourColour.red;
				outP->green = outlineFourColour.green;
				outP->blue = outlineFourColour.blue;
				outP->alpha = 1.0;
			}
			else if (outlineFourType == 2) {
				outP->red = gradientColourTwo.red + rDiff * (multiplier * float(xL));
				outP->green = gradientColourTwo.green + gDiff * (multiplier * float(xL));
				outP->blue = gradientColourTwo.blue + bDiff * (multiplier * float(xL));
				outP->alpha = 1.0;
			}
			else {
				if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
					outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->alpha = 1.0;
				}
				else {
					outP->red = gradientColourTwo.red;
					outP->green = gradientColourTwo.green;
					outP->blue = gradientColourTwo.blue;
					outP->alpha = 1.0;
				}
			}
		}

		return err;
	}

	static PF_Err
		OutlineFiveFunc32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel32 samplePixel;
		int neightborMatchCounter = 0;

		PF_FpLong decays[5] = { 1.4, 1.2, 1, .45, .2 };
		PF_FpLong decaysTwo[5] = { .2, .45, 1, 1.2, 1.4 };

		int outlineOneThickness;
		int outlineTwoThickness;
		int outlineThreeThickness;
		int outlineFourThickness;
		int outlineFiveThickness;

		if (ziP->thicknessDecay > 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decays[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decays[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decays[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decays[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decays[4] * (ziP->thicknessDecay * .01));
		}
		else if (ziP->thicknessDecay < 0) {
			outlineOneThickness = ziP->outlineOneThickness * (decaysTwo[0] * (ziP->thicknessDecay * .01));
			outlineTwoThickness = ziP->outlineTwoThickness * (decaysTwo[1] * (ziP->thicknessDecay * .01));
			outlineThreeThickness = ziP->outlineThreeThickness * (decaysTwo[2] * (ziP->thicknessDecay * .01));
			outlineFourThickness = ziP->outlineFourThickness * (decaysTwo[3] * (ziP->thicknessDecay * .01));
			outlineFiveThickness = ziP->outlineFiveThickness * (decaysTwo[4] * (ziP->thicknessDecay * .01));
		}
		else {
			outlineOneThickness = ziP->outlineOneThickness;
			outlineTwoThickness = ziP->outlineTwoThickness;
			outlineThreeThickness = ziP->outlineThreeThickness;
			outlineFourThickness = ziP->outlineFourThickness;
			outlineFiveThickness = ziP->outlineFiveThickness;
		}

		int outlineOneType = ziP->outlineOneTypeInt;
		int outlineTwoType = ziP->outlineTwoTypeInt;
		int outlineThreeType = ziP->outlineThreeTypeInt;
		int outlineFourType = ziP->outlineFourTypeInt;
		int outlineFiveType = ziP->outlineFiveTypeInt;

		PF_Pixel32 outlineOneColour, outlineTwoColour, outlineThreeColour, outlineFourColour, outlineFiveColour;

		outlineOneColour.red = ziP->outlineColourOne.red * .00392;
		outlineOneColour.green = ziP->outlineColourOne.green * .00392;
		outlineOneColour.blue = ziP->outlineColourOne.blue * .00392;
		outlineOneColour.alpha = 1.0;

		outlineTwoColour.red = ziP->outlineColourTwo.red * .00392;
		outlineTwoColour.green = ziP->outlineColourTwo.green * .00392;
		outlineTwoColour.blue = ziP->outlineColourTwo.blue * .00392;
		outlineTwoColour.alpha = 1.0;

		outlineThreeColour.red = ziP->outlineColourThree.red * .00392;
		outlineThreeColour.green = ziP->outlineColourThree.green * .00392;
		outlineThreeColour.blue = ziP->outlineColourThree.blue * .00392;
		outlineThreeColour.alpha = 1.0;

		outlineFourColour.red = ziP->outlineColourFour.red * .00392;
		outlineFourColour.green = ziP->outlineColourFour.green * .00392;
		outlineFourColour.blue = ziP->outlineColourFour.blue * .00392;
		outlineFourColour.alpha = 1.0;

		outlineFiveColour.red = ziP->outlineColourFive.red * .00392;
		outlineFiveColour.green = ziP->outlineColourFive.green * .00392;
		outlineFiveColour.blue = ziP->outlineColourFive.blue * .00392;
		outlineFiveColour.alpha = 1.0;

		PF_Pixel32 gradientColourOne, gradientColourTwo;

		bool rightBool, leftBool, topBool, botBool = FALSE;
		PF_FpLong multiplier = 1.0 / float(ziP->width);
		PF_FpLong rDiff = gradientColourTwo.red - gradientColourOne.red;
		PF_FpLong gDiff = gradientColourTwo.green - gradientColourOne.green;
		PF_FpLong bDiff = gradientColourTwo.blue - gradientColourOne.blue;

		bool keepSearching = true;
		int halfHeight = int(float(ziP->width / 2) + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness);

		if (inP->alpha == 0) {
			// checking right neighbour

			if (ziP->numOutlines == 5) {

				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (outlineFiveType == 1) {
						outP->red = outlineFiveColour.red;
						outP->green = outlineFiveColour.green;
						outP->blue = outlineFiveColour.blue;
						outP->alpha = 1.0;
					}
					else if (outlineFiveType == 2) {
						// gradient
						outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
						outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
						outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
						outP->alpha = 1.0;
					}
					else {
						if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
							outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
							outP->alpha = 1.0;
						}
						else {
							outP->red = gradientColourTwo.red;
							outP->green = gradientColourTwo.green;
							outP->blue = gradientColourTwo.blue;
							outP->alpha = 1.0;
						}
					}
					keepSearching = false;

				}

				// checking left neighbour
				if (keepSearching) {
					ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
						INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						&ziP->samp_pb,
						&samplePixel));
					if (samplePixel.alpha > 0) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 1.0;
						}
						else if (outlineFiveType == 2) {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 1.0;
						}
						else {
							if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
								outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->alpha = 1.0;
							}
							else {
								outP->red = gradientColourTwo.red;
								outP->green = gradientColourTwo.green;
								outP->blue = gradientColourTwo.blue;
								outP->alpha = 1.0;
							}
						}
						keepSearching = false;
					}
				}

				// checking top neighbour
				if (keepSearching) {
					ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
						INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						&ziP->samp_pb,
						&samplePixel));
					if (samplePixel.alpha > 0) {

						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 1.0;
						}
						else if (outlineFiveType == 2) {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 1.0;
						}
						else {
							if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
								outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->alpha = 1.0;
							}
							else {
								outP->red = gradientColourTwo.red;
								outP->green = gradientColourTwo.green;
								outP->blue = gradientColourTwo.blue;
								outP->alpha = 1.0;
							}
						}
						keepSearching = false;
						// [602, 832]
					}
				}

				if (keepSearching) {
					// checking bottom neighbour
					ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
						INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						&ziP->samp_pb,
						&samplePixel));
					if (samplePixel.alpha > 0) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 1.0;
						}
						else if (outlineFiveType == 2) {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 1.0;
						}
						else {
							if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
								outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->alpha = 1.0;
							}
							else {
								outP->red = gradientColourTwo.red;
								outP->green = gradientColourTwo.green;
								outP->blue = gradientColourTwo.blue;
								outP->alpha = 1.0;
							}
						}
						keepSearching = false;
					}
				}


				if (keepSearching) {
					ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
						INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness),
						INT2FIX(yL),
						&ziP->samp_pb,
						&samplePixel));
					if (samplePixel.alpha > 0) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 1.0;
						}
						else if (outlineFiveType == 2) {
							// gradient
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 1.0;
						}
						else {
							if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
								outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->alpha = 1.0;
							}
							else {
								outP->red = gradientColourTwo.red;
								outP->green = gradientColourTwo.green;
								outP->blue = gradientColourTwo.blue;
								outP->alpha = 1.0;
							}
						}
						keepSearching = false;

					}
				}

				if (keepSearching) {
					// checking left neighbour
					ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
						INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						INT2FIX(yL),
						&ziP->samp_pb,
						&samplePixel));
					if (samplePixel.alpha > 0) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 1.0;
						}
						else if (outlineFiveType == 2) {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 1.0;
						}
						else {
							if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
								outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->alpha = 1.0;
							}
							else {
								outP->red = gradientColourTwo.red;
								outP->green = gradientColourTwo.green;
								outP->blue = gradientColourTwo.blue;
								outP->alpha = 1.0;
							}
						}
						keepSearching = false;
					}
				}

				if (keepSearching) {
					// checking top neighbour
					ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
						INT2FIX(xL),
						INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						&ziP->samp_pb,
						&samplePixel));
					if (samplePixel.alpha > 0) {

						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 1.0;
						}
						else if (outlineFiveType == 2) {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 1.0;
						}
						else {
							if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
								outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->alpha = 1.0;
							}
							else {
								outP->red = gradientColourTwo.red;
								outP->green = gradientColourTwo.green;
								outP->blue = gradientColourTwo.blue;
								outP->alpha = 1.0;
							}
						}
						keepSearching = false;
						// [602, 832]
					}
				}

				if (keepSearching) {
					// checking bottom neighbour
					ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
						INT2FIX(xL),
						INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
						&ziP->samp_pb,
						&samplePixel));
					if (samplePixel.alpha > 0) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 1.0;
						}
						else if (outlineFiveType == 2) {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 1.0;
						}
						else {
							if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
								outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
								outP->alpha = 1.0;
							}
							else {
								outP->red = gradientColourTwo.red;
								outP->green = gradientColourTwo.green;
								outP->blue = gradientColourTwo.blue;
								outP->alpha = 1.0;
							}
						}
						keepSearching = false;

					}
				}
			}

			if (keepSearching == true) {
				outP->red = 0.0;
				outP->green = 0.0;
				outP->blue = 0.0;
				outP->alpha = 0.0;
			}

		}


		else {
			if (outlineFiveType == 1) {
				outP->red = outlineFiveColour.red;
				outP->green = outlineFiveColour.green;
				outP->blue = outlineFiveColour.blue;
				outP->alpha = 1.0;
			}
			else if (outlineFiveType == 2) {
				outP->red = gradientColourTwo.red + rDiff * (multiplier * float(xL));
				outP->green = gradientColourTwo.green + gDiff * (multiplier * float(xL));
				outP->blue = gradientColourTwo.blue + bDiff * (multiplier * float(xL));
				outP->alpha = 1.0;
			}
			else {
				if (distanceToCenter(xL, yL, ziP->width, ziP->height) <= halfHeight) {
					outP->red = (gradientColourOne.red + rDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->green = (gradientColourOne.green + gDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->blue = (gradientColourOne.blue + bDiff * (float(distanceToCenter(xL, yL, ziP->width, ziP->height)) / halfHeight));
					outP->alpha = 1.0;
				}
				else {
					outP->red = gradientColourTwo.red;
					outP->green = gradientColourTwo.green;
					outP->blue = gradientColourTwo.blue;
					outP->alpha = 1.0;
				}
			}
		}



		return err;
	}

	static PF_Err
		TrimPathsFiveFunc32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel32 samplePixel;
		int neightborMatchCounter = 0;

		PF_FpLong decays[5] = { 1.4, 1.2, 1, .45, .2 };
		PF_FpLong decaysTwo[5] = { .2, .45, 1, 1.2, 1.4 };

		PF_FpLong start = ziP->outlineFiveStart;
		PF_FpLong end = ziP->outlineFiveEnd;
		PF_FpLong offset = ziP->outlineFiveOffset;

		return err;
	}

	static PF_Err
		addOneWidth32(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel32* inP,
			PF_Pixel32* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel32 samplePixel;
		int neightborMatchCounter = 0;
		bool rightBool, leftBool, topBool, botBool = FALSE;


		if (inP->alpha == 0) {
			// checking right neighbour
			ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
				INT2FIX(xL + 1),
				INT2FIX(yL),
				&ziP->samp_pb,
				&samplePixel));
			if (samplePixel.red == 1.0) {
				outP->red = 1.0;
				outP->green = 0.0;
				outP->blue = 0.0;
				outP->alpha = 1.0;

				// checking left neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL - 1),
					INT2FIX(yL),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.red == 0.0 && samplePixel.green == 1.0 && samplePixel.blue == 0.0) {
					outP->red = 0.0;
					outP->green = 1.0;
					outP->blue = 0.0;
					outP->alpha = 1.0;
				}

				// checking top neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL - 1),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.red == 0.0 && samplePixel.green == 0.0 && samplePixel.blue == 1.0) {
					outP->red = 0.0;
					outP->green = 0.0;
					outP->blue = 1.0;
					outP->alpha = 1.0;
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.SamplingFloatSuite1()->subpixel_sample_float(ziP->in_data.effect_ref,
					INT2FIX(xL),
					INT2FIX(yL + 1),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.red == 1.0 && samplePixel.green == 1.0 && samplePixel.blue == 0.0) {
					outP->red = 1.0;
					outP->green = 1.0;
					outP->blue = 0.0;
					outP->alpha = 1.0;
				}
			}
		}
		else {
			outP->red = 0.0;
			outP->green = 1.0;
			outP->blue = 0.0;
			outP->alpha = 0.0;
		}


		return err;
	}

	static PF_Err
		OutlineFunc16(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel16* inP,
			PF_Pixel16* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel16 samplePixel;
		int neightborMatchCounter = 0;

		//PF_FpLong decays[5] = { 1, .7, .3, .25, .2 };
		PF_FpLong decays[5] = { .2, .25, .3, .7, 1 };

		int outlineOneThickness;
		int outlineTwoThickness;
		int outlineThreeThickness;
		int outlineFourThickness;
		int outlineFiveThickness;

		if (ziP->thicknessDecay > 0) {
			outlineOneThickness = ziP->outlineOneThickness - (ziP->outlineOneThickness * (decays[0] * (ziP->thicknessDecay * .01)));
			outlineTwoThickness = ziP->outlineTwoThickness - (ziP->outlineTwoThickness * (decays[1] * (ziP->thicknessDecay * .01)));
			outlineThreeThickness = ziP->outlineThreeThickness - (ziP->outlineThreeThickness * (decays[2] * (ziP->thicknessDecay * .01)));
			outlineFourThickness = ziP->outlineFourThickness - (ziP->outlineFourThickness * (decays[3] * (ziP->thicknessDecay * .01)));
			outlineFiveThickness = ziP->outlineFiveThickness - (ziP->outlineFiveThickness * (decays[4] * (ziP->thicknessDecay * .01)));
		}
		else {
			outlineOneThickness = ziP->outlineOneThickness;
			outlineTwoThickness = ziP->outlineTwoThickness;
			outlineThreeThickness = ziP->outlineThreeThickness;
			outlineFourThickness = ziP->outlineFourThickness;
			outlineFiveThickness = ziP->outlineFiveThickness;
		}

		int outlineOneType = ziP->outlineOneTypeInt;
		int outlineTwoType = ziP->outlineTwoTypeInt;
		int outlineThreeType = ziP->outlineThreeTypeInt;
		int outlineFourType = ziP->outlineFourTypeInt;
		int outlineFiveType = ziP->outlineFiveTypeInt;

		PF_Pixel32 outlineOneColour, outlineTwoColour, outlineThreeColour, outlineFourColour, outlineFiveColour;

		outlineOneColour.red = ziP->outlineColourOne.red * 128.5;
		outlineOneColour.green = ziP->outlineColourOne.green * 128.5;
		outlineOneColour.blue = ziP->outlineColourOne.blue * 128.5;
		outlineOneColour.alpha = 32768;

		outlineTwoColour.red = ziP->outlineColourTwo.red * 128.5;
		outlineTwoColour.green = ziP->outlineColourTwo.green * 128.5;
		outlineTwoColour.blue = ziP->outlineColourTwo.blue * 128.5;
		outlineTwoColour.alpha = 32768;

		outlineThreeColour.red = ziP->outlineColourThree.red * 128.5;
		outlineThreeColour.green = ziP->outlineColourThree.green * 128.5;
		outlineThreeColour.blue = ziP->outlineColourThree.blue * 128.5;
		outlineThreeColour.alpha = 32768;

		outlineFourColour.red = ziP->outlineColourFour.red * 128.5;
		outlineFourColour.green = ziP->outlineColourFour.green * 128.5;
		outlineFourColour.blue = ziP->outlineColourFour.blue * 128.5;
		outlineFourColour.alpha = 32768;

		outlineFiveColour.red = ziP->outlineColourFive.red * 128.5;
		outlineFiveColour.green = ziP->outlineColourFive.green * 128.5;
		outlineFiveColour.blue = ziP->outlineColourFive.blue * 128.5;
		outlineFiveColour.alpha = 32768;

		PF_Pixel32 gradientColourOne, gradientColourTwo;

		bool rightBool, leftBool, topBool, botBool = FALSE;
		PF_FpLong multiplier = 1.0 / float(ziP->width);
		PF_FpLong rDiff = gradientColourTwo.red - gradientColourOne.red;
		PF_FpLong gDiff = gradientColourTwo.green - gradientColourOne.green;
		PF_FpLong bDiff = gradientColourTwo.blue - gradientColourOne.blue;

		if (inP->alpha == 0) {
			// checking right neighbour
			if (ziP->numOutlines == 5) {
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 32768;
						}
						else {
							// gradient
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}


			if (ziP->numOutlines >= 4) {
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}

			if (ziP->numOutlines >= 3) {
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}

			if (ziP->numOutlines >= 2) {
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}


			if (ziP->numOutlines >= 1) {
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness),
					INT2FIX(yL + (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness)),
					INT2FIX(yL - (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineOneType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 32768;
						}
						else if (outlineOneType == 2) {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
						else {

						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness)),
					INT2FIX(yL - (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineOneType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling16Suite1()->subpixel_sample16(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness)),
					INT2FIX(yL + (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineOneType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 32768;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 32768;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}


		}
		else { // end check if alpha == 0 
			outP->red = inP->red;
			outP->green = inP->green;
			outP->blue = inP->blue;
			outP->alpha = inP->alpha;
		}

		return err;
	}

	static PF_Err
		OutlineFunc8(
			void* refcon,
			A_long		xL,
			A_long		yL,
			PF_Pixel8* inP,
			PF_Pixel8* outP)
	{
		PF_Err		err = PF_Err_NONE;

		AlphaOutlineInfo* ziP = reinterpret_cast<AlphaOutlineInfo*>(refcon);
		PF_FpLong	tempF = 0;

		AEGP_SuiteHandler suites(ziP->in_data.pica_basicP);

		PF_Pixel samplePixel;
		int neightborMatchCounter = 0;

		//PF_FpLong decays[5] = { 1, .7, .3, .25, .2 };
		PF_FpLong decays[5] = { .2, .25, .3, .7, 1 };

		int outlineOneThickness;
		int outlineTwoThickness;
		int outlineThreeThickness;
		int outlineFourThickness;
		int outlineFiveThickness;

		if (ziP->thicknessDecay > 0) {
			outlineOneThickness = ziP->outlineOneThickness - (ziP->outlineOneThickness * (decays[0] * (ziP->thicknessDecay * .01)));
			outlineTwoThickness = ziP->outlineTwoThickness - (ziP->outlineTwoThickness * (decays[1] * (ziP->thicknessDecay * .01)));
			outlineThreeThickness = ziP->outlineThreeThickness - (ziP->outlineThreeThickness * (decays[2] * (ziP->thicknessDecay * .01)));
			outlineFourThickness = ziP->outlineFourThickness - (ziP->outlineFourThickness * (decays[3] * (ziP->thicknessDecay * .01)));
			outlineFiveThickness = ziP->outlineFiveThickness - (ziP->outlineFiveThickness * (decays[4] * (ziP->thicknessDecay * .01)));
		}
		else {
			outlineOneThickness = ziP->outlineOneThickness;
			outlineTwoThickness = ziP->outlineTwoThickness;
			outlineThreeThickness = ziP->outlineThreeThickness;
			outlineFourThickness = ziP->outlineFourThickness;
			outlineFiveThickness = ziP->outlineFiveThickness;
		}

		int outlineOneType = ziP->outlineOneTypeInt;
		int outlineTwoType = ziP->outlineTwoTypeInt;
		int outlineThreeType = ziP->outlineThreeTypeInt;
		int outlineFourType = ziP->outlineFourTypeInt;
		int outlineFiveType = ziP->outlineFiveTypeInt;

		PF_Pixel32 outlineOneColour, outlineTwoColour, outlineThreeColour, outlineFourColour, outlineFiveColour;

		outlineOneColour.red = ziP->outlineColourOne.red;
		outlineOneColour.green = ziP->outlineColourOne.green;
		outlineOneColour.blue = ziP->outlineColourOne.blue;
		outlineOneColour.alpha = 255;

		outlineTwoColour.red = ziP->outlineColourTwo.red;
		outlineTwoColour.green = ziP->outlineColourTwo.green;
		outlineTwoColour.blue = ziP->outlineColourTwo.blue;
		outlineTwoColour.alpha = 255;

		outlineThreeColour.red = ziP->outlineColourThree.red;
		outlineThreeColour.green = ziP->outlineColourThree.green;
		outlineThreeColour.blue = ziP->outlineColourThree.blue;
		outlineThreeColour.alpha = 255;

		outlineFourColour.red = ziP->outlineColourFour.red;
		outlineFourColour.green = ziP->outlineColourFour.green;
		outlineFourColour.blue = ziP->outlineColourFour.blue;
		outlineFourColour.alpha = 255;

		outlineFiveColour.red = ziP->outlineColourFive.red;
		outlineFiveColour.green = ziP->outlineColourFive.green;
		outlineFiveColour.blue = ziP->outlineColourFive.blue;
		outlineFiveColour.alpha = 255;

		PF_Pixel32 gradientColourOne, gradientColourTwo;

		bool rightBool, leftBool, topBool, botBool = FALSE;
		PF_FpLong multiplier = 1.0 / float(ziP->width);
		PF_FpLong rDiff = gradientColourTwo.red - gradientColourOne.red;
		PF_FpLong gDiff = gradientColourTwo.green - gradientColourOne.green;
		PF_FpLong bDiff = gradientColourTwo.blue - gradientColourOne.blue;

		if (inP->alpha == 0) {
			// checking right neighbour
			if (ziP->numOutlines == 5) {
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 255;
						}
						else {
							// gradient
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness + outlineFiveThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFiveEnabledInt == 1) {
						if (outlineFiveType == 1) {
							outP->red = outlineFiveColour.red;
							outP->green = outlineFiveColour.green;
							outP->blue = outlineFiveColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}


			if (ziP->numOutlines >= 4) {
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness + outlineFourThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineFourEnabledInt == 1) {
						if (outlineFourType == 1) {
							outP->red = outlineFourColour.red;
							outP->green = outlineFourColour.green;
							outP->blue = outlineFourColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}

			if (ziP->numOutlines >= 3) {
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness + outlineThreeThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness + outlineThreeThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineThreeEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineThreeColour.red;
							outP->green = outlineThreeColour.green;
							outP->blue = outlineThreeColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}

			if (ziP->numOutlines >= 2) {
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness + outlineTwoThickness),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineThreeType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL - (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness + outlineTwoThickness)),
					INT2FIX(yL + (outlineOneThickness + outlineTwoThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineTwoEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineTwoColour.red;
							outP->green = outlineTwoColour.green;
							outP->blue = outlineTwoColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}


			if (ziP->numOutlines >= 1) {
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + outlineOneThickness),
					INT2FIX(yL + (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineTwoType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking left neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness)),
					INT2FIX(yL - (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineOneType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}

				// checking top neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL + (outlineOneThickness)),
					INT2FIX(yL - (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineOneType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
				// [602, 832]
				// checking bottom neighbour
				ERR(suites.Sampling8Suite1()->subpixel_sample(ziP->in_data.effect_ref,
					INT2FIX(xL - (outlineOneThickness)),
					INT2FIX(yL + (outlineOneThickness)),
					&ziP->samp_pb,
					&samplePixel));
				if (samplePixel.alpha > 0) {
					if (ziP->outlineOneEnabledInt == 1) {
						if (outlineOneType == 1) {
							outP->red = outlineOneColour.red;
							outP->green = outlineOneColour.green;
							outP->blue = outlineOneColour.blue;
							outP->alpha = 255;
						}
						else {
							outP->red = gradientColourOne.red + rDiff * (multiplier * float(xL));
							outP->green = gradientColourOne.green + gDiff * (multiplier * float(xL));
							outP->blue = gradientColourOne.blue + bDiff * (multiplier * float(xL));
							outP->alpha = 255;
						}
					}
					else {
						outP->red = 0.0;
						outP->green = 0.0;
						outP->blue = 0.0;
						outP->alpha = 0.0;
					}
				}
			}


		}
		else { // end check if alpha == 0 
			outP->red = inP->red;
			outP->green = inP->green;
			outP->blue = inP->blue;
			outP->alpha = inP->alpha;
		}

		return err;
	}

	static PF_Pixel16
		convertRGBA8To16(PF_Pixel8 c8) {
		PF_Pixel16 c16;
		c16.red = c8.red * 128.5019607843137;
		c16.green = c8.green * 128.5019607843137;
		c16.blue = c8.blue * 128.5019607843137;
		c16.alpha = c8.alpha * 128.5019607843137;

		return c16;
	}

	static PF_Pixel32
		convertRGBA8To32(PF_Pixel8 c8) {
		PF_Pixel32 c32;
		c32.red = c8.red * .003921568627451;
		c32.green = c8.green * .003921568627451;
		c32.blue = c8.blue * .003921568627451;
		c32.alpha = c8.alpha * .003921568627451;

		return c32;
	}

static PF_Err
GPUDeviceSetup(
	PF_InData	*in_dataP,
	PF_OutData	*out_dataP,
	PF_GPUDeviceSetupExtra *extraP)
{
	PF_Err err = PF_Err_NONE;

	PF_GPUDeviceInfo device_info;
	AEFX_CLR_STRUCT(device_info);

	AEFX_SuiteScoper<PF_HandleSuite1> handle_suite = AEFX_SuiteScoper<PF_HandleSuite1>(	in_dataP,
																					   kPFHandleSuite,
																					   kPFHandleSuiteVersion1,
																					   out_dataP);

	AEFX_SuiteScoper<PF_GPUDeviceSuite1> gpuDeviceSuite =
	AEFX_SuiteScoper<PF_GPUDeviceSuite1>(in_dataP,
										 kPFGPUDeviceSuite,
										 kPFGPUDeviceSuiteVersion1,
										 out_dataP);

	gpuDeviceSuite->GetDeviceInfo(in_dataP->effect_ref,
								  extraP->input->device_index,
								  &device_info);

	// Load and compile the kernel - a real plugin would cache binaries to disk

	if (extraP->input->what_gpu == PF_GPU_Framework_CUDA) {
		// Nothing to do here. CUDA Kernel statically linked
		out_dataP->out_flags2 = PF_OutFlag2_SUPPORTS_GPU_RENDER_F32;
	} else if (extraP->input->what_gpu == PF_GPU_Framework_OPENCL) {

		PF_Handle gpu_dataH	= handle_suite->host_new_handle(sizeof(OpenCLGPUData));
		OpenCLGPUData *cl_gpu_data = reinterpret_cast<OpenCLGPUData *>(*gpu_dataH);

		cl_int result = CL_SUCCESS;

		char const *k16fString = "#define GF_OPENCL_SUPPORTS_16F 0\n";

		size_t sizes[] = { strlen(k16fString), strlen(kSDK_Invert_ProcAmp_Kernel_OpenCLString) };
		char const *strings[] = { k16fString, kSDK_Invert_ProcAmp_Kernel_OpenCLString };
		cl_context context = (cl_context)device_info.contextPV;
		cl_device_id device = (cl_device_id)device_info.devicePV;

		cl_program program;
		if(!err) {
			program = clCreateProgramWithSource(context, 2, &strings[0], &sizes[0], &result);
			CL_ERR(result);
		}

		CL_ERR(clBuildProgram(program, 1, &device, "-cl-single-precision-constant -cl-fast-relaxed-math", 0, 0));

		if (!err) {
			cl_gpu_data->solid_kernel = clCreateKernel(program, "SolidOutlineKernel", &result);
			CL_ERR(result);

			cl_gpu_data->inout_kernel = clCreateKernel(program, "InOutKernel", &result);
			CL_ERR(result);
		}



		extraP->output->gpu_data = gpu_dataH;

		out_dataP->out_flags2 = PF_OutFlag2_SUPPORTS_GPU_RENDER_F32;
	}
#if HAS_METAL
	else if (extraP->input->what_gpu == PF_GPU_Framework_METAL)
	{
		ScopedAutoreleasePool pool;

		//Create a library from source
		NSString *source = [NSString stringWithCString:kSDK_Invert_ProcAmp_Kernel_MetalString encoding:NSUTF8StringEncoding];
		id<MTLDevice> device = (id<MTLDevice>)device_info.devicePV;

		NSError *error = nil;
		id<MTLLibrary> library = [[device newLibraryWithSource:source options:nil error:&error] autorelease];

		// An error code is set for Metal compile warnings, so use nil library as the error signal
		if(!err && !library) {
			err = NSError2PFErr(error);
		}
        

		// For debugging only. This will contain Metal compile warnings and erorrs.
		NSString *getError = error.localizedDescription;

		PF_Handle metal_handle = handle_suite->host_new_handle(sizeof(MetalGPUData));
        
        /*
        PF_Handle metal_handleTwo = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleThree = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleFour = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleFive = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleSix = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleSeven = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleEight = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleNine = handle_suite->host_new_handle(sizeof(MetalGPUData));
        PF_Handle metal_handleTen = handle_suite->host_new_handle(sizeof(MetalGPUData));
         */
        
		MetalGPUData *metal_data = reinterpret_cast<MetalGPUData *>(*metal_handle);
        
        /*
        MetalGPUData *metal_dataTwo = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataThree = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataFour = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataFive = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataSix = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataSeven = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataEight = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataNine = reinterpret_cast<MetalGPUData *>(*metal_handle);
        MetalGPUData *metal_dataTen = reinterpret_cast<MetalGPUData *>(*metal_handle);
         */

		//Create pipeline state from function extracted from library
		if (err == PF_Err_NONE)
		{
			id<MTLFunction> solid_function = nil;
            id<MTLFunction> solid_functionTwo = nil;
            id<MTLFunction> solid_functionThree = nil;
            id<MTLFunction> solid_functionFour = nil;
            id<MTLFunction> solid_functionFive = nil;
            id<MTLFunction> solid_functionSix = nil;
            id<MTLFunction> solid_functionSeven = nil;
            id<MTLFunction> solid_functionEight = nil;
            id<MTLFunction> solid_functionNine = nil;
            id<MTLFunction> solid_functionTen = nil;
			NSString *solid_name = [NSString stringWithCString:"SolidOutlineKernel" encoding:NSUTF8StringEncoding];


			solid_function =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionTwo =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionThree =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionFour =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionFive =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionSix =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionSeven =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionEight =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionNine =  [ [library newFunctionWithName:solid_name] autorelease];
            solid_functionTen =  [ [library newFunctionWithName:solid_name] autorelease];
			
			if (!solid_function) {
				err = PF_Err_INTERNAL_STRUCT_DAMAGED;
			}

			if (!err) {
				metal_data->solid_pipeline = [device newComputePipelineStateWithFunction:solid_function error:&error];
                metal_data->solid_pipelineTwo = [device newComputePipelineStateWithFunction:solid_functionTwo error:&error];
                metal_data->solid_pipelineThree = [device newComputePipelineStateWithFunction:solid_functionThree error:&error];
                metal_data->solid_pipelineFour = [device newComputePipelineStateWithFunction:solid_functionFour error:&error];
                metal_data->solid_pipelineFive = [device newComputePipelineStateWithFunction:solid_functionFive error:&error];
                metal_data->solid_pipelineSix = [device newComputePipelineStateWithFunction:solid_functionSix error:&error];
                metal_data->solid_pipelineSeven = [device newComputePipelineStateWithFunction:solid_functionSeven error:&error];
                metal_data->solid_pipelineEight = [device newComputePipelineStateWithFunction:solid_functionEight error:&error];
                metal_data->solid_pipelineNine = [device newComputePipelineStateWithFunction:solid_functionNine error:&error];
                metal_data->solid_pipelineTen = [device newComputePipelineStateWithFunction:solid_functionTen error:&error];
				err = NSError2PFErr(error);
			}

			
			if(!err) {
				extraP->output->gpu_data = metal_handle;
				out_dataP->out_flags2 = PF_OutFlag2_SUPPORTS_GPU_RENDER_F32;
			}
		}
	}
#endif
	return err;
}


static PF_Err
GPUDeviceSetdown(
	PF_InData	*in_dataP,
	PF_OutData	*out_dataP,
	PF_GPUDeviceSetdownExtra *extraP)
{
	PF_Err err = PF_Err_NONE;

	if (extraP->input->what_gpu == PF_GPU_Framework_OPENCL)
	{
		PF_Handle gpu_dataH = (PF_Handle)extraP->input->gpu_data;
		OpenCLGPUData *cl_gpu_dataP = reinterpret_cast<OpenCLGPUData *>(*gpu_dataH);

		(void)clReleaseKernel (cl_gpu_dataP->solid_kernel);
		(void)clReleaseKernel (cl_gpu_dataP->inout_kernel);
		
		AEFX_SuiteScoper<PF_HandleSuite1> handle_suite = AEFX_SuiteScoper<PF_HandleSuite1>(	in_dataP,
																						   kPFHandleSuite,
																						   kPFHandleSuiteVersion1,
																						   out_dataP);
		
		handle_suite->host_dispose_handle(gpu_dataH);
	}
	
	return err;
}


static PF_Err 
FilterImage16 (
	void		*refcon, 
	A_long		xL, 
	A_long		yL, 
	PF_Pixel16	*inP,
	PF_Pixel16	*outP)
{
	PF_Err			err = PF_Err_NONE;

	ProcAmp2Params*infoP = reinterpret_cast<ProcAmp2Params*>(refcon);

	PF_Pixel16 tmp;
	tmp.red =   32768 - inP->red;
	tmp.green = 32768 - inP->green;
	tmp.blue =  32768 - inP->blue;

	/* RGB -> YUV */
	A_u_short srcY ((((int32_t)(tmp.red) *  9798  + (int32_t)(tmp.green) *  19235 + (int32_t)(tmp.blue) *  3735) + 16384) >> 15);
	A_short srcU   ((((int32_t)(tmp.red) * -5529  + (int32_t)(tmp.green) * -10855 + (int32_t)(tmp.blue) * 16384) + 16384) >> 15);
	A_short srcV   ((((int32_t)(tmp.red) * 16384 + (int32_t)(tmp.green) *  -13720 + (int32_t)(tmp.blue) * -2664) + 16384) >> 15);

	/* Render ProcAmp */
	/*int32_t contrast =   (int32_t)(infoP->mContrast         * 32768.0f + 0.5f);
	int32_t brightness = (int32_t)(infoP->mBrightness       * 32768.0f + 0.5f);
	int32_t cosSat =     (int32_t)(infoP->mHueCosSaturation * 32768.0f + 0.5f);
	int32_t sinHue =     (int32_t)(infoP->mHueSinSaturation * 32768.0f + 0.5f);

	int32_t dstY = ((contrast * srcY) + brightness * 32768 + 16384) >> 15;
	int32_t dstU = ((srcU * cosSat) + (srcV * -sinHue) + 16384) >> 15;
	int32_t dstV = ((srcV * cosSat) + (srcU *  sinHue) + 16384) >> 15;*/

	/* YUV -> RGB */
	int32_t dstR = 15;
	int32_t dstG = 15;
	int32_t dstB = 15;

	outP->red =   MIN( MAX(0, dstR), 32768);
	outP->green = MIN( MAX(0, dstG), 32768);
	outP->blue =  MIN( MAX(0, dstB), 32768);
	outP->alpha = inP->alpha;

	return err;
}

static PF_Err
FilterImage8 (
	 void		*refcon,
	 A_long		xL, 
	 A_long		yL, 
	 PF_Pixel8	*inP,
	 PF_Pixel8	*outP)
{
	PF_Err			err = PF_Err_NONE;

	// Rescale and call the 16-bit version.
	PF_Pixel16 tmpSrc;
	
	// rescale [0..255] -> [0..32768]
	tmpSrc.red =   (int32_t)((inP->red   * 257) >> 1) + (inP->red   & 0x1);
	tmpSrc.green = (int32_t)((inP->green * 257) >> 1) + (inP->green & 0x1);
	tmpSrc.blue =  (int32_t)((inP->blue  * 257) >> 1) + (inP->blue  & 0x1);
	tmpSrc.alpha = (int32_t)((inP->alpha * 257) >> 1) + (inP->alpha & 0x1);

	PF_Pixel16 tmpDst;
	err = FilterImage16(refcon, xL, yL, &tmpSrc, &tmpDst);

	if(!err) {
		outP->red =   (A_u_char)( (tmpDst.red   >> 7) - ((tmpDst.red   - 1) >> 14) );
		outP->green = (A_u_char)( (tmpDst.green >> 7) - ((tmpDst.green - 1) >> 14) );
		outP->blue =  (A_u_char)( (tmpDst.blue  >> 7) - ((tmpDst.blue  - 1) >> 14) );
		outP->alpha = inP->alpha;
	}

	return err;
}


static PF_Err
FilterImage32 (
	 void			*refcon,
	 A_long			xL, 
	 A_long			yL, 
	 PF_PixelFloat	*inP, 
	 PF_PixelFloat	*outP)
{
	PF_Err			err = PF_Err_NONE;

	ProcAmp2Params*infoP = reinterpret_cast<ProcAmp2Params*>(refcon);

	PF_PixelFloat tmp;
	tmp.red   = 1.0f - inP->red;
	tmp.green = 1.0f - inP->green;
	tmp.blue  = 1.0f - inP->blue;

	/* RGB -> YUV */
	float srcY = tmp.red * 0.299f     + tmp.green * 0.587f     + tmp.blue * 0.114f;
	float srcU = tmp.red * -0.168736f + tmp.green * -0.331264f + tmp.blue * 0.5f;
	float srcV = tmp.red * 0.5f       + tmp.green * -0.418688f + tmp.blue * -0.081312f;

	/* Render ProcAmp */
	/*float dstY = (infoP->mContrast * srcY) + infoP->mBrightness;
	float dstU = (srcU * infoP->mHueCosSaturation) + (srcV * -infoP->mHueSinSaturation);
	float dstV = (srcV * infoP->mHueCosSaturation) + (srcU *  infoP->mHueSinSaturation);*/

	/* YUV -> RGB */
	outP->red   = 1.402f;
	outP->green = -0.714136f;
	outP->blue  = 0.0f;
	outP->alpha = inP->alpha;

	return err;
}


static PF_Err
Render ( 
	PF_InData		*in_dataP,
	PF_OutData		*out_dataP,
	PF_ParamDef		*params[],
	PF_LayerDef		*output )
{
	if (in_dataP->appl_id == 'PrMr')
	{
		PF_LayerDef* src = &params[0]->u.ld;
		PF_LayerDef* dest = output;
		
		const char* srcData = (const char*)src->data;
		char* destData = (char*)dest->data;

		float brightness = 100.0f;
		

		for (int y = 0; y < output->height; ++y, srcData += src->rowbytes, destData += dest->rowbytes)
		{
			for (int x = 0; x < output->width; ++x)
			{
				float v = ((const float*)srcData)[x * 4 + 0];
				float u = ((const float*)srcData)[x * 4 + 1];
				float y = ((const float*)srcData)[x * 4 + 2];
				float a = ((const float*)srcData)[x * 4 + 3];

				// invert
				y = 1.0f - y;
				u *= -1.0f;
				v *= -1.0f;

				
				((float*)destData)[x * 4 + 3] = a;
			}
		}
	}

	return PF_Err_NONE;
}


static void
DisposePreRenderData(
	void *pre_render_dataPV)
{
	if(pre_render_dataPV) {
		ProcAmp2ParamsMaster *infoP = reinterpret_cast<ProcAmp2ParamsMaster*>(pre_render_dataPV);
		free(infoP);
	}
}


static PF_Err
PreRender(
	PF_InData			*in_dataP,
	PF_OutData			*out_dataP,
	PF_PreRenderExtra	*extraP)
{
	PF_Err err = PF_Err_NONE;
	PF_CheckoutResult in_result;
	PF_RenderRequest req = extraP->input->output_request;

	extraP->output->flags |= PF_RenderOutputFlag_GPU_RENDER_POSSIBLE;

	ProcAmp2ParamsMaster *infoP	= reinterpret_cast<ProcAmp2ParamsMaster*>( malloc(sizeof(ProcAmp2ParamsMaster)) );

	if (infoP) {

		// Querying parameters to demoonstrate they are available at PreRender, and data can be passed from PreRender to Render with pre_render_data.
		PF_ParamDef cur_param;
		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINES, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->numOutlines = int(cur_param.u.sd.value);

		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_SIZE, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->sizeOne = cur_param.u.fs_d.value;
		infoP->sizeTwo = cur_param.u.fs_d.value;
		infoP->sizeThree = cur_param.u.fs_d.value;
		infoP->sizeFour = cur_param.u.fs_d.value;
		infoP->sizeFive = cur_param.u.fs_d.value;
		infoP->sizeSix = cur_param.u.fs_d.value;
		infoP->sizeSeven = cur_param.u.fs_d.value;
		infoP->sizeEight = cur_param.u.fs_d.value;
		infoP->sizeNine = cur_param.u.fs_d.value;
		infoP->sizeTen = cur_param.u.fs_d.value;

		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_DECAY, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->decay = int(cur_param.u.fs_d.value);


		//ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_TRANSFORM_POSITION, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->positionX = 0.0f;
		//infoP->positionX = FIX_2_FLOAT(cur_param.u.td.x_value) * -1.0f;
		infoP->positionY = 0.0f;
		//infoP->positionY = FIX_2_FLOAT(cur_param.u.td.y_value) * -1.0f;



		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURPALETTE, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));

		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURSEED, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));

		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_ALLOUTLINESTOPICSTART, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));

		
		infoP->outlineOneEnabled = true;

		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEONE_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourOne = cur_param.u.cd.value.red / 255.0;
		infoP->gColourOne = cur_param.u.cd.value.green / 255.0;
		infoP->bColourOne = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineTwoEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETWO_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourTwo = cur_param.u.cd.value.red / 255.0;
		infoP->gColourTwo = cur_param.u.cd.value.green / 255.0;
		infoP->bColourTwo = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineThreeEnabled = true;

		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETHREE_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourThree = cur_param.u.cd.value.red / 255.0;
		infoP->gColourThree = cur_param.u.cd.value.green / 255.0;
		infoP->bColourThree = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineFourEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFOUR_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourFour = cur_param.u.cd.value.red / 255.0;
		infoP->gColourFour = cur_param.u.cd.value.green / 255.0;
		infoP->bColourFour = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineFiveEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFIVE_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourFive = cur_param.u.cd.value.red / 255.0;
		infoP->gColourFive = cur_param.u.cd.value.green / 255.0;
		infoP->bColourFive = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineSixEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESIX_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourSix = cur_param.u.cd.value.red / 255.0;
		infoP->gColourSix = cur_param.u.cd.value.green / 255.0;
		infoP->bColourSix = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineSevenEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESEVEN_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourSeven = cur_param.u.cd.value.red / 255.0;
		infoP->gColourSeven = cur_param.u.cd.value.green / 255.0;
		infoP->bColourSeven = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineEightEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEEIGHT_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourEight = cur_param.u.cd.value.red / 255.0;
		infoP->gColourEight = cur_param.u.cd.value.green / 255.0;
		infoP->bColourEight = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineNineEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINENINE_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourNine = cur_param.u.cd.value.red / 255.0;
		infoP->gColourNine = cur_param.u.cd.value.green / 255.0;
		infoP->bColourNine = cur_param.u.cd.value.blue / 255.0;

		infoP->outlineTenEnabled = true;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETEN_COLOUR, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));
		infoP->rColourTen = cur_param.u.cd.value.red / 255.0;
		infoP->gColourTen = cur_param.u.cd.value.green / 255.0;
		infoP->bColourTen = cur_param.u.cd.value.blue / 255.0;


		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_ALLOUTLINESTOPICEND, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));

		ERR(PF_CHECKOUT_PARAM(in_dataP, ALPHAOUTLINE_OUTLINEPROPERTIES_TOPIC_END, in_dataP->current_time, in_dataP->time_step, in_dataP->time_scale, &cur_param));

		extraP->output->pre_render_data = infoP;
		extraP->output->delete_pre_render_data_func = DisposePreRenderData;
		
		ERR(extraP->cb->checkout_layer(	in_dataP->effect_ref,
									   ALPHAOUTLINE_INPUT,
									   ALPHAOUTLINE_INPUT,
									   &req,
									   in_dataP->current_time,
									   in_dataP->time_step,
									   in_dataP->time_scale,
									   &in_result));

		
		UnionLRect(&in_result.result_rect, 		&extraP->output->result_rect);
		UnionLRect(&in_result.max_result_rect, 	&extraP->output->max_result_rect);
	} else {
		err = PF_Err_OUT_OF_MEMORY;
	}
	return err;
}


static PF_Err
SmartRenderCPU(
	PF_InData				*in_data,
	PF_OutData				*out_data,
	PF_PixelFormat			pixel_format,
	PF_EffectWorld			*input_worldP,
	PF_EffectWorld			*output_worldP,
	PF_SmartRenderExtra		*extraP,
	ProcAmp2ParamsMaster			*infoP)
{
	PF_Err				err = PF_Err_NONE;
	PF_Err				err2 = PF_Err_NONE;
	PF_PixelFormat format = PF_PixelFormat_INVALID;
	PF_WorldSuite2* wsP = NULL;
	AEGP_CompositeSuite2* poop;

	A_Rect* src_rect;

	AEGP_SuiteHandler	suites(in_data->pica_basicP);

	/*	Put interesting code here. */
	AlphaOutlineInfo			biP;
	AEFX_CLR_STRUCT(biP);
	A_long				linesL = 0;


	linesL = output_worldP->extent_hint.bottom - output_worldP->extent_hint.top;


	PF_NewWorldFlags	flags = PF_NewWorldFlag_CLEAR_PIXELS;
	PF_Boolean			deepB = PF_WORLD_IS_DEEP(output_worldP);

	if (deepB) {
		flags |= PF_NewWorldFlag_DEEP_PIXELS;
	}


	ERR(AEFX_AcquireSuite(in_data,
		out_data,
		kPFWorldSuite,
		kPFWorldSuiteVersion2,
		"Couldn't load suite.",
		(void**)&wsP));


	if (!err) {

		ERR(wsP->PF_GetPixelFormat(input_worldP, &format));

		// pixel depth switch
		switch (format) {
		case PF_PixelFormat_ARGB128:


			ERR(IterateFloat(in_data,
				0,								// progress base
				output_worldP->height,							// progress final
				input_worldP,	// src 				// area - null for all pixels
				(void*)&biP,					// refcon - your custom data pointer
				GenerateBlackWorld32,				// pixel function pointer
				output_worldP));

			break;
		case PF_PixelFormat_ARGB64:
			ERR(suites.Iterate16Suite1()->iterate(in_data,
				0,								// progress base
				output_worldP->height,							// progress final
				input_worldP,	// src 
				NULL,							// area - null for all pixels
				(void*)&biP,					// refcon - your custom data pointer
				GenerateBlackWorld16,				// pixel function pointer
				output_worldP));
			break;
		case PF_PixelFormat_ARGB32:
			ERR(suites.Iterate8Suite1()->iterate(in_data,
				0,								// progress base
				output_worldP->height,							// progress final
				input_worldP,	// src 
				NULL,							// area - null for all pixels
				(void*)&biP,					// refcon - your custom data pointer
				GenerateBlackWorld8,				// pixel function pointer
				output_worldP));
			break;
		}


	}


	ERR2(AEFX_ReleaseSuite(in_data,
		out_data,
		kPFWorldSuite,
		kPFWorldSuiteVersion2,
		"Coludn't release suite."));

	return err;
}


static size_t
RoundUp(
	size_t inValue,
	size_t inMultiple)
{
	return inValue ? ((inValue + inMultiple - 1) / inMultiple) * inMultiple : 0;
}






size_t DivideRoundUp(
					 size_t inValue,
					 size_t inMultiple)
{
	return inValue ? (inValue + inMultiple - 1) / inMultiple: 0;
}




static PF_Err
SmartRenderGPU(
	PF_InData				*in_dataP,
	PF_OutData				*out_dataP,
	PF_PixelFormat			pixel_format,
	PF_EffectWorld			*input_worldP,
	PF_EffectWorld			*output_worldP,
	PF_SmartRenderExtra		*extraP,
	ProcAmp2ParamsMaster			*infoP)
{
	PF_Err			err		= PF_Err_NONE;

	AEFX_SuiteScoper<PF_GPUDeviceSuite1> gpu_suite = AEFX_SuiteScoper<PF_GPUDeviceSuite1>( in_dataP,
																						  kPFGPUDeviceSuite,
																						  kPFGPUDeviceSuiteVersion1,
																						  out_dataP);

	if(pixel_format != PF_PixelFormat_GPU_BGRA128) {
		err = PF_Err_UNRECOGNIZED_PARAM_TYPE;
	}
	A_long bytes_per_pixel = 16;

	PF_GPUDeviceInfo device_info;
	ERR(gpu_suite->GetDeviceInfo(in_dataP->effect_ref, extraP->input->device_index, &device_info));

	// Allocate an intermediate buffer for extra kernel steps
	// Here we use this buffer to invert color in CUDA
	PF_EffectWorld *intermediate_buffer;
	PF_EffectWorld *intermediate_bufferTwo;

	ERR(gpu_suite->CreateGPUWorld(in_dataP->effect_ref,
								  extraP->input->device_index,
								  input_worldP->width,
								  input_worldP->height,
								  input_worldP->pix_aspect_ratio,
								  in_dataP->field,
								  pixel_format,
		true,
								  &intermediate_buffer));

	ERR(gpu_suite->CreateGPUWorld(in_dataP->effect_ref,
		extraP->input->device_index,
		input_worldP->width,
		input_worldP->height,
		input_worldP->pix_aspect_ratio,
		in_dataP->field,
		pixel_format,
		true,
		&intermediate_bufferTwo));
	

	void *src_mem = 0;
	ERR(gpu_suite->GetGPUWorldData(in_dataP->effect_ref, input_worldP, &src_mem));

	void *dst_mem = 0;
	ERR(gpu_suite->GetGPUWorldData(in_dataP->effect_ref, output_worldP, &dst_mem));

	void *im_mem = 0;
	void *im_memTwo = 0;

	ERR(gpu_suite->GetGPUWorldData(in_dataP->effect_ref, intermediate_buffer, &im_mem));
	ERR(gpu_suite->GetGPUWorldData(in_dataP->effect_ref, intermediate_bufferTwo, &im_memTwo));
	

	// read the parameters
	ProcAmp2ParamsMaster procamp_params_master;
	ProcAmp2Params procamp_params;
    ProcAmp2Params procamp_paramsTwo;
    ProcAmp2Params procamp_paramsThree;
    ProcAmp2Params procamp_paramsFour;
    ProcAmp2Params procamp_paramsFive;
    ProcAmp2Params procamp_paramsSix;
    ProcAmp2Params procamp_paramsSeven;
    ProcAmp2Params procamp_paramsEight;
    ProcAmp2Params procamp_paramsNine;
    ProcAmp2Params procamp_paramsTen;


	A_long src_row_bytes = input_worldP->rowbytes;
	A_long tmp_row_bytes = intermediate_buffer->rowbytes;
	A_long dst_row_bytes = output_worldP->rowbytes;

	procamp_params_master.mWidth = input_worldP->width;
	procamp_params_master.mHeight = input_worldP->height;

	procamp_params_master.mSrcPitch = src_row_bytes / bytes_per_pixel;
	procamp_params_master.mDstPitch = dst_row_bytes / bytes_per_pixel;
	procamp_params_master.m16f = (pixel_format != PF_PixelFormat_GPU_BGRA128);

	procamp_params_master.numOutlines = int(infoP->numOutlines);
	procamp_params_master.decay = infoP->decay/100.0;

	procamp_params_master.positionX = int(infoP->positionX);
	procamp_params_master.positionY = int(infoP->positionY);

	procamp_params_master.sizeOne = int(infoP->sizeOne);
	procamp_params_master.sizeTwo = int(infoP->sizeTwo);
	procamp_params_master.sizeThree = int(infoP->sizeThree);
	procamp_params_master.sizeFour = int(infoP->sizeFour);
	procamp_params_master.sizeFive = int(infoP->sizeFive);
	procamp_params_master.sizeSix = int(infoP->sizeSix);
	procamp_params_master.sizeSeven = int(infoP->sizeSeven);
	procamp_params_master.sizeEight = int(infoP->sizeEight);
	procamp_params_master.sizeNine = int(infoP->sizeNine);
	procamp_params_master.sizeTen = int(infoP->sizeTen);

	procamp_params_master.outlineOneEnabled = infoP->outlineOneEnabled;
	procamp_params_master.outlineTwoEnabled = infoP->outlineTwoEnabled;
	procamp_params_master.outlineThreeEnabled = infoP->outlineThreeEnabled;
	procamp_params_master.outlineFourEnabled = infoP->outlineFourEnabled;
	procamp_params_master.outlineFiveEnabled = infoP->outlineFiveEnabled;
	procamp_params_master.outlineSixEnabled = infoP->outlineSixEnabled;
	procamp_params_master.outlineSevenEnabled = infoP->outlineSevenEnabled;
	procamp_params_master.outlineEightEnabled = infoP->outlineEightEnabled;
	procamp_params_master.outlineNineEnabled = infoP->outlineNineEnabled;
	procamp_params_master.outlineTenEnabled = infoP->outlineTenEnabled;

	float decay = procamp_params_master.decay;
	if (procamp_params_master.decay > 0) { 
		if (procamp_params_master.decay > 99) procamp_params_master.decay = 100;
		decay *= -1;
        
	}
    
    if(decay == -0.0f) decay = 0.0f;

	int outlineAmount = procamp_params_master.numOutlines-1;
	int indexNumOne = 1;
	int indexNumTwo = 2;
	int indexNumThree = 3;
	int indexNumFour = 4;
	int indexNumFive = 5;
	int indexNumSix = 6;
	int indexNumSeven = 7;
	int indexNumEight = 8;
	int indexNumNine = 9;
	int indexNumTen = 10;

	float oSizeOne = procamp_params_master.sizeOne;
	float cSizeOne = 0;
	if (procamp_params_master.numOutlines == 1) cSizeOne = procamp_params_master.sizeOne;

	float decayCalcOne = 1.0 + (1.0 - float(indexNumOne) / float(outlineAmount)) * decay;
	if (isnan(decayCalcOne)) decayCalcOne = 0.0;
	//if (decay != 0) {
		(procamp_params_master.outlineOneEnabled) ? procamp_params_master.sizeOne = cSizeOne + (oSizeOne * decayCalcOne) : procamp_params_master.sizeOne = 0;
	//}

		//cSizeOne = 0;

	float oSizeTwo = oSizeOne;
	float cSizeTwo = cSizeOne;


	float decayCalcTwo = 1.0 + (1.0 - float(indexNumTwo) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineTwoEnabled) ? procamp_params_master.sizeTwo = cSizeTwo + (oSizeTwo * decayCalcTwo) : procamp_params_master.sizeTwo = 0;
	

	float oSizeThree = oSizeOne;
	float cSizeThree = cSizeOne;

	float decayCalcThree = 1.0 + (1.0 - float(indexNumThree) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineThreeEnabled) ? procamp_params_master.sizeThree = cSizeThree + (oSizeThree * decayCalcThree) : procamp_params_master.sizeThree = 0;

	float oSizeFour = oSizeOne;
	float cSizeFour = cSizeOne;

	float decayCalcFour = 1.0 + (1.0 - float(indexNumFour) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineFourEnabled) ? procamp_params_master.sizeFour = cSizeFour + (oSizeFour * decayCalcFour) : procamp_params_master.sizeFour = 0;

	float oSizeFive = oSizeOne;
	float cSizeFive = cSizeOne;

	float decayCalcFive = 1.0 + (1.0 - float(indexNumFive) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineFiveEnabled) ? procamp_params_master.sizeFive = cSizeFive + (oSizeFive * decayCalcFive) : procamp_params_master.sizeFive = 0;

	float oSizeSix = oSizeOne;
	float cSizeSix = cSizeOne;

	float decayCalcSix = 1.0 + (1.0 - float(indexNumSix) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineSixEnabled) ? procamp_params_master.sizeSix = cSizeSix + (oSizeSix * decayCalcSix) : procamp_params_master.sizeSix = 0;

	float oSizeSeven = oSizeOne;
	float cSizeSeven = cSizeOne;

	float decayCalcSeven = 1.0 + (1.0 - float(indexNumSeven) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineSevenEnabled) ? procamp_params_master.sizeSeven = cSizeSeven + (oSizeSeven * decayCalcSeven) : procamp_params_master.sizeSeven = 0;

	float oSizeEight = oSizeOne;
	float cSizeEight = cSizeOne;

	float decayCalcEight = 1.0 + (1.0 - float(indexNumEight) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineEightEnabled) ? procamp_params_master.sizeEight = cSizeEight + (oSizeEight * decayCalcEight) : procamp_params_master.sizeEight = 0;

	float oSizeNine = oSizeOne;
	float cSizeNine = cSizeOne;

	float decayCalcNine = 1.0 + (1.0 - float(indexNumNine) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineNineEnabled) ? procamp_params_master.sizeNine = cSizeNine + (oSizeNine * decayCalcNine) : procamp_params_master.sizeNine = 0;

	float oSizeTen = oSizeOne;
	float cSizeTen = cSizeOne;

	float decayCalcTen = 1.0 + (1.0 - float(indexNumTen) / float(outlineAmount)) * decay;
	(procamp_params_master.outlineTenEnabled) ? procamp_params_master.sizeTen = cSizeTen + (oSizeTen * decayCalcTen) : procamp_params_master.sizeTen = 0;

	if (procamp_params_master.decay > 0) {
		float one = procamp_params_master.sizeOne;
		float two = procamp_params_master.sizeTwo;
		float three = procamp_params_master.sizeThree;
		float four = procamp_params_master.sizeFour;
		float five = procamp_params_master.sizeFive;
		float six = procamp_params_master.sizeSix;
		float seven = procamp_params_master.sizeSeven;
		float eight = procamp_params_master.sizeEight;
		float nine = procamp_params_master.sizeNine;
		float ten = procamp_params_master.sizeTen;

		procamp_params_master.sizeOne = ten;
		procamp_params_master.sizeTwo = nine;
		procamp_params_master.sizeThree = eight;
		procamp_params_master.sizeFour = seven;
		procamp_params_master.sizeFive = six;
		procamp_params_master.sizeSix = five;
		procamp_params_master.sizeSeven = four;
		procamp_params_master.sizeEight = three;
		procamp_params_master.sizeNine = two;
		procamp_params_master.sizeTen = one;
	}

	procamp_params_master.sizeOne = int(procamp_params_master.sizeOne / in_dataP->downsample_x.den);
	procamp_params_master.sizeTwo = int(procamp_params_master.sizeTwo / in_dataP->downsample_x.den);
	procamp_params_master.sizeThree = int(procamp_params_master.sizeThree / in_dataP->downsample_x.den);
	procamp_params_master.sizeFour = int(procamp_params_master.sizeFour / in_dataP->downsample_x.den);
	procamp_params_master.sizeFive = int(procamp_params_master.sizeFive / in_dataP->downsample_x.den);
	procamp_params_master.sizeSix = int(procamp_params_master.sizeSix / in_dataP->downsample_x.den);
	procamp_params_master.sizeSeven = int(procamp_params_master.sizeSeven / in_dataP->downsample_x.den);
	procamp_params_master.sizeEight = int(procamp_params_master.sizeEight / in_dataP->downsample_x.den);
	procamp_params_master.sizeNine = int(procamp_params_master.sizeNine / in_dataP->downsample_x.den);
	procamp_params_master.sizeTen = int(procamp_params_master.sizeTen / in_dataP->downsample_x.den);

	procamp_params_master.rColourOne = infoP->rColourOne;
	procamp_params_master.gColourOne = infoP->gColourOne;
	procamp_params_master.bColourOne = infoP->bColourOne;

	procamp_params_master.rColourTwo = infoP->rColourTwo;
	procamp_params_master.gColourTwo = infoP->gColourTwo;
	procamp_params_master.bColourTwo = infoP->bColourTwo;

	procamp_params_master.rColourThree = infoP->rColourThree;
	procamp_params_master.gColourThree = infoP->gColourThree;
	procamp_params_master.bColourThree = infoP->bColourThree;

	procamp_params_master.rColourFour = infoP->rColourFour;
	procamp_params_master.gColourFour = infoP->gColourFour;
	procamp_params_master.bColourFour = infoP->bColourFour;

	procamp_params_master.rColourFive = infoP->rColourFive;
	procamp_params_master.gColourFive = infoP->gColourFive;
	procamp_params_master.bColourFive = infoP->bColourFive;

	procamp_params_master.rColourSix = infoP->rColourSix;
	procamp_params_master.gColourSix = infoP->gColourSix;
	procamp_params_master.bColourSix = infoP->bColourSix;


	procamp_params_master.rColourSeven = infoP->rColourSeven;
	procamp_params_master.gColourSeven = infoP->gColourSeven;
	procamp_params_master.bColourSeven = infoP->bColourSeven;

	procamp_params_master.rColourEight = infoP->rColourEight;
	procamp_params_master.gColourEight = infoP->gColourEight;
	procamp_params_master.bColourEight = infoP->bColourEight;

	procamp_params_master.rColourNine = infoP->rColourNine;
	procamp_params_master.gColourNine = infoP->gColourNine;
	procamp_params_master.bColourNine = infoP->bColourNine;

	procamp_params_master.rColourTen = infoP->rColourTen;
	procamp_params_master.gColourTen = infoP->gColourTen;
	procamp_params_master.bColourTen = infoP->bColourTen;

	if (!err && extraP->input->what_gpu == PF_GPU_Framework_OPENCL)
	{
		PF_Handle gpu_dataH = (PF_Handle)extraP->input->gpu_data;
		OpenCLGPUData* cl_gpu_dataP = reinterpret_cast<OpenCLGPUData*>(*gpu_dataH);

		cl_mem cl_src_mem = (cl_mem)src_mem;
		cl_mem cl_im_mem = (cl_mem)im_mem;
		cl_mem cl_im_memTwo = (cl_mem)im_memTwo;
		cl_mem cl_dst_mem = (cl_mem)dst_mem;

		cl_uint solid_param_index = 0;

		// Launch the kernel
		size_t threadBlock[2] = { 16, 16 };
		size_t grid[2] = { RoundUp(procamp_params_master.mWidth, threadBlock[0]), RoundUp(procamp_params_master.mHeight, threadBlock[1]) };

		// SOLID COLOUR HANDLERS
		if (procamp_params_master.numOutlines > 1) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_src_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}
		else if (procamp_params_master.numOutlines == 1) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_src_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourOne));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}


		// outline 2
		if (procamp_params_master.numOutlines > 2) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));

		}
		else if (procamp_params_master.numOutlines == 2) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}


		// outline 3

		if (procamp_params_master.numOutlines > 3) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));

		}
		else if (procamp_params_master.numOutlines == 3) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourThree));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}



		// outline 4
		if (procamp_params_master.numOutlines > 4) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeFour));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}
		else if (procamp_params_master.numOutlines == 4) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeFour));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

		// outline 5
		if (procamp_params_master.numOutlines > 5) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}
		else if (procamp_params_master.numOutlines == 5) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

		// outline 6
		if (procamp_params_master.numOutlines > 6) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeSix));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}
		else if (procamp_params_master.numOutlines == 6) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeSix));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

		// outline 7
		if (procamp_params_master.numOutlines > 7) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeSeven));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}
		else if (procamp_params_master.numOutlines == 7) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeSeven));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

		// outline 8
		if (procamp_params_master.numOutlines > 8) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeEight));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}
		else if (procamp_params_master.numOutlines == 8) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeEight));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

		// outline 9
		if (procamp_params_master.numOutlines > 9) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeNine));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}
		else if (procamp_params_master.numOutlines == 9) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_memTwo));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeNine));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

		// outline 10
		if (procamp_params_master.numOutlines == 10) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_im_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.sizeTen));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.rColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.gColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(float), &procamp_params_master.bColourFive));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionX));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.positionY));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->solid_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->solid_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

		if (procamp_params_master.numOutlines == 0) {
			solid_param_index = 0;
			CL_ERR(clSetKernelArg(cl_gpu_dataP->inout_kernel, solid_param_index++, sizeof(cl_mem), &cl_src_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->inout_kernel, solid_param_index++, sizeof(cl_mem), &cl_dst_mem));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->inout_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mSrcPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->inout_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mDstPitch));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->inout_kernel, solid_param_index++, sizeof(int), &procamp_params_master.m16f));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->inout_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mWidth));
			CL_ERR(clSetKernelArg(cl_gpu_dataP->inout_kernel, solid_param_index++, sizeof(int), &procamp_params_master.mHeight));

			CL_ERR(clEnqueueNDRangeKernel(
				(cl_command_queue)device_info.command_queuePV,
				cl_gpu_dataP->inout_kernel,
				2,
				0,
				grid,
				threadBlock,
				0,
				0,
				0));
		}

	}
	#if HAS_CUDA
		else if (!err && extraP->input->what_gpu == PF_GPU_Framework_CUDA) {

		if (procamp_params_master.positionX > procamp_params_master.sizeOne) procamp_params_master.positionX = procamp_params_master.sizeOne;
		if (procamp_params_master.positionY > procamp_params_master.sizeOne) procamp_params_master.positionY = procamp_params_master.sizeOne;

			// SOLID COLOUR HANDLERS
			if (procamp_params_master.numOutlines > 1) {
				SolidOutline(
					(const float*)src_mem,
					(float*)im_mem,
					procamp_params_master.sizeOne,
					procamp_params_master.rColourOne,
					procamp_params_master.gColourOne,
					procamp_params_master.bColourOne,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 1) {
				SolidOutline(
					(const float*)src_mem,
					(float*)dst_mem,
					procamp_params_master.sizeOne,
					procamp_params_master.rColourOne,
					procamp_params_master.gColourOne,
					procamp_params_master.bColourOne,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else {

			}

			if (procamp_params_master.positionX > procamp_params_master.sizeTwo) procamp_params_master.positionX = procamp_params_master.sizeTwo;
			if (procamp_params_master.positionY > procamp_params_master.sizeTwo) procamp_params_master.positionY = procamp_params_master.sizeTwo;
		
		// outline 2
			if (procamp_params_master.numOutlines > 2) {
				SolidOutline(
					(const float*)im_mem,
					(float*)im_memTwo,
					procamp_params_master.sizeTwo,
					procamp_params_master.rColourTwo,
					procamp_params_master.gColourTwo,
					procamp_params_master.bColourTwo,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 2) {
				SolidOutline(
					(const float*)im_mem,
					(float*)dst_mem,
					procamp_params_master.sizeTwo,
					procamp_params_master.rColourTwo,
					procamp_params_master.gColourTwo,
					procamp_params_master.bColourTwo,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
		
			if (procamp_params_master.positionX > procamp_params_master.sizeThree) procamp_params_master.positionX = procamp_params_master.sizeThree;
			if (procamp_params_master.positionY > procamp_params_master.sizeThree) procamp_params_master.positionY = procamp_params_master.sizeThree;

		// outline 3
			if (procamp_params_master.numOutlines > 3) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)im_mem,
					procamp_params_master.sizeThree,
					procamp_params_master.rColourThree,
					procamp_params_master.gColourThree,
					procamp_params_master.bColourThree,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 3) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)dst_mem,
					procamp_params_master.sizeThree,
					procamp_params_master.rColourThree,
					procamp_params_master.gColourThree,
					procamp_params_master.bColourThree,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.positionX > procamp_params_master.sizeFour) procamp_params_master.positionX = procamp_params_master.sizeFour;
			if (procamp_params_master.positionY > procamp_params_master.sizeFour) procamp_params_master.positionY = procamp_params_master.sizeFour;
		
			// outline 4
			if (procamp_params_master.numOutlines > 4) {
				SolidOutline(
					(const float*)im_mem,
					(float*)im_memTwo,
					procamp_params_master.sizeFour,
					procamp_params_master.rColourFour,
					procamp_params_master.gColourFour,
					procamp_params_master.bColourFour,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 4) {
				SolidOutline(
					(const float*)im_mem,
					(float*)dst_mem,
					procamp_params_master.sizeFour,
					procamp_params_master.rColourFour,
					procamp_params_master.gColourFour,
					procamp_params_master.bColourFour,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.positionX > procamp_params_master.sizeFive) procamp_params_master.positionX = procamp_params_master.sizeFive;
			if (procamp_params_master.positionY > procamp_params_master.sizeFive) procamp_params_master.positionY = procamp_params_master.sizeFive;
		
			// outline 5
			if (procamp_params_master.numOutlines > 5) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)im_mem,
					procamp_params_master.sizeFive,
					procamp_params_master.rColourFive,
					procamp_params_master.gColourFive,
					procamp_params_master.bColourFive,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 5) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)dst_mem,
					procamp_params_master.sizeFive,
					procamp_params_master.rColourFive,
					procamp_params_master.gColourFive,
					procamp_params_master.bColourFive,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.positionX > procamp_params_master.sizeSix) procamp_params_master.positionX = procamp_params_master.sizeSix;
			if (procamp_params_master.positionY > procamp_params_master.sizeSix) procamp_params_master.positionY = procamp_params_master.sizeSix;

			// outline 6
			if (procamp_params_master.numOutlines > 6) {
				SolidOutline(
					(const float*)im_mem,
					(float*)im_memTwo,
					procamp_params_master.sizeSix,
					procamp_params_master.rColourSix,
					procamp_params_master.gColourSix,
					procamp_params_master.bColourSix,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 6) {
				SolidOutline(
					(const float*)im_mem,
					(float*)dst_mem,
					procamp_params_master.sizeSix,
					procamp_params_master.rColourSix,
					procamp_params_master.gColourSix,
					procamp_params_master.bColourSix,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.positionX > procamp_params_master.sizeSeven) procamp_params_master.positionX = procamp_params_master.sizeSeven;
			if (procamp_params_master.positionY > procamp_params_master.sizeSeven) procamp_params_master.positionY = procamp_params_master.sizeSeven;

			// outline 7
			if (procamp_params_master.numOutlines > 7) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)im_mem,
					procamp_params_master.sizeSeven,
					procamp_params_master.rColourSeven,
					procamp_params_master.gColourSeven,
					procamp_params_master.bColourSeven,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 7) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)dst_mem,
					procamp_params_master.sizeSeven,
					procamp_params_master.rColourSeven,
					procamp_params_master.gColourSeven,
					procamp_params_master.bColourSeven,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.positionX > procamp_params_master.sizeEight) procamp_params_master.positionX = procamp_params_master.sizeEight;
			if (procamp_params_master.positionY > procamp_params_master.sizeEight) procamp_params_master.positionY = procamp_params_master.sizeEight;

			// outline 8
			if (procamp_params_master.numOutlines > 8) {
				SolidOutline(
					(const float*)im_mem,
					(float*)im_memTwo,
					procamp_params_master.sizeEight,
					procamp_params_master.rColourEight,
					procamp_params_master.gColourEight,
					procamp_params_master.bColourEight,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 8) {
				SolidOutline(
					(const float*)im_mem,
					(float*)dst_mem,
					procamp_params_master.sizeEight,
					procamp_params_master.rColourEight,
					procamp_params_master.gColourEight,
					procamp_params_master.bColourEight,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.positionX > procamp_params_master.sizeNine) procamp_params_master.positionX = procamp_params_master.sizeNine;
			if (procamp_params_master.positionY > procamp_params_master.sizeNine) procamp_params_master.positionY = procamp_params_master.sizeNine;

			// outline 9
			if (procamp_params_master.numOutlines > 9) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)im_mem,
					procamp_params_master.sizeNine,
					procamp_params_master.rColourNine,
					procamp_params_master.gColourNine,
					procamp_params_master.bColourNine,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}
			else if (procamp_params_master.numOutlines == 9) {
				SolidOutline(
					(const float*)im_memTwo,
					(float*)dst_mem,
					procamp_params_master.sizeNine,
					procamp_params_master.rColourNine,
					procamp_params_master.gColourNine,
					procamp_params_master.bColourNine,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.positionX > procamp_params_master.sizeTen) procamp_params_master.positionX = procamp_params_master.sizeTen;
			if (procamp_params_master.positionY > procamp_params_master.sizeTen) procamp_params_master.positionY = procamp_params_master.sizeTen;

			// outline 10
			if (procamp_params_master.numOutlines > 9) {

				SolidOutline(
					(const float*)im_mem,
					(float*)dst_mem,
					procamp_params_master.sizeTen,
					procamp_params_master.rColourTen,
					procamp_params_master.gColourTen,
					procamp_params_master.bColourTen,
					procamp_params_master.positionX,
					procamp_params_master.positionY,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (procamp_params_master.numOutlines == 0) {
				InOut(
					(const float*)src_mem,
					(float*)dst_mem,
					procamp_params_master.mSrcPitch,
					procamp_params_master.mDstPitch,
					procamp_params_master.m16f,
					procamp_params_master.mWidth,
					procamp_params_master.mHeight);
			}

			if (cudaPeekAtLastError() != cudaSuccess) {
				err = PF_Err_INTERNAL_STRUCT_DAMAGED;
			}

		}
	#endif
	#if HAS_METAL
		else if (!err && extraP->input->what_gpu == PF_GPU_Framework_METAL)
		{
		ScopedAutoreleasePool pool;

		Handle metal_handle = (Handle)extraP->input->gpu_data;
		MetalGPUData* metal_dataP = reinterpret_cast<MetalGPUData*>(*metal_handle);

		procamp_params.size = int(procamp_params_master.sizeOne);
		procamp_params.rColour = procamp_params_master.rColourOne;
		procamp_params.gColour = procamp_params_master.gColourOne;
		procamp_params.bColour = procamp_params_master.bColourOne;
		procamp_params.positionX = int(procamp_params_master.positionX);
		procamp_params.positionY = int(procamp_params_master.positionY);
		procamp_params.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_params.mDstPitch = procamp_params_master.mDstPitch;
		procamp_params.m16f = procamp_params_master.m16f;
		procamp_params.mWidth = procamp_params_master.mWidth;
		procamp_params.mHeight = procamp_params_master.mHeight;

		procamp_paramsTwo.size = int(procamp_params_master.sizeTwo);
		procamp_paramsTwo.rColour = procamp_params_master.rColourTwo;
		procamp_paramsTwo.gColour = procamp_params_master.gColourTwo;
		procamp_paramsTwo.bColour = procamp_params_master.bColourTwo;
		procamp_paramsTwo.positionX = int(procamp_params_master.positionX);
		procamp_paramsTwo.positionY = int(procamp_params_master.positionY);
		procamp_paramsTwo.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsTwo.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsTwo.m16f = procamp_params_master.m16f;
		procamp_paramsTwo.mWidth = procamp_params_master.mWidth;
		procamp_paramsTwo.mHeight = procamp_params_master.mHeight;

		procamp_paramsThree.size = int(procamp_params_master.sizeThree);
		procamp_paramsThree.rColour = procamp_params_master.rColourThree;
		procamp_paramsThree.gColour = procamp_params_master.gColourThree;
		procamp_paramsThree.bColour = procamp_params_master.bColourThree;
		procamp_paramsThree.positionX = int(procamp_params_master.positionX);
		procamp_paramsThree.positionY = int(procamp_params_master.positionY);
		procamp_paramsThree.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsThree.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsThree.m16f = procamp_params_master.m16f;
		procamp_paramsThree.mWidth = procamp_params_master.mWidth;
		procamp_paramsThree.mHeight = procamp_params_master.mHeight;

		procamp_paramsFour.size = int(procamp_params_master.sizeFour);
		procamp_paramsFour.rColour = procamp_params_master.rColourFour;
		procamp_paramsFour.gColour = procamp_params_master.gColourFour;
		procamp_paramsFour.bColour = procamp_params_master.bColourFour;
		procamp_paramsFour.positionX = int(procamp_params_master.positionX);
		procamp_paramsFour.positionY = int(procamp_params_master.positionY);
		procamp_paramsFour.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsFour.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsFour.m16f = procamp_params_master.m16f;
		procamp_paramsFour.mWidth = procamp_params_master.mWidth;
		procamp_paramsFour.mHeight = procamp_params_master.mHeight;

		procamp_paramsFive.size = int(procamp_params_master.sizeFive);
		procamp_paramsFive.rColour = procamp_params_master.rColourFive;
		procamp_paramsFive.gColour = procamp_params_master.gColourFive;
		procamp_paramsFive.bColour = procamp_params_master.bColourFive;
		procamp_paramsFive.positionX = int(procamp_params_master.positionX);
		procamp_paramsFive.positionY = int(procamp_params_master.positionY);
		procamp_paramsFive.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsFive.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsFive.m16f = procamp_params_master.m16f;
		procamp_paramsFive.mWidth = procamp_params_master.mWidth;
		procamp_paramsFive.mHeight = procamp_params_master.mHeight;

		procamp_paramsSix.size = int(procamp_params_master.sizeSix);
		procamp_paramsSix.rColour = procamp_params_master.rColourSix;
		procamp_paramsSix.gColour = procamp_params_master.gColourSix;
		procamp_paramsSix.bColour = procamp_params_master.bColourSix;
		procamp_paramsSix.positionX = int(procamp_params_master.positionX);
		procamp_paramsSix.positionY = int(procamp_params_master.positionY);
		procamp_paramsSix.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsSix.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsSix.m16f = procamp_params_master.m16f;
		procamp_paramsSix.mWidth = procamp_params_master.mWidth;
		procamp_paramsSix.mHeight = procamp_params_master.mHeight;

		procamp_paramsSeven.size = int(procamp_params_master.sizeSeven);
		procamp_paramsSeven.rColour = procamp_params_master.rColourSeven;
		procamp_paramsSeven.gColour = procamp_params_master.gColourSeven;
		procamp_paramsSeven.bColour = procamp_params_master.bColourSeven;
		procamp_paramsSeven.positionX = int(procamp_params_master.positionX);
		procamp_paramsSeven.positionY = int(procamp_params_master.positionY);
		procamp_paramsSeven.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsSeven.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsSeven.m16f = procamp_params_master.m16f;
		procamp_paramsSeven.mWidth = procamp_params_master.mWidth;
		procamp_paramsSeven.mHeight = procamp_params_master.mHeight;

		procamp_paramsEight.size = int(procamp_params_master.sizeEight);
		procamp_paramsEight.rColour = procamp_params_master.rColourEight;
		procamp_paramsEight.gColour = procamp_params_master.gColourEight;
		procamp_paramsEight.bColour = procamp_params_master.bColourEight;
		procamp_paramsEight.positionX = int(procamp_params_master.positionX);
		procamp_paramsEight.positionY = int(procamp_params_master.positionY);
		procamp_paramsEight.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsEight.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsEight.m16f = procamp_params_master.m16f;
		procamp_paramsEight.mWidth = procamp_params_master.mWidth;
		procamp_paramsEight.mHeight = procamp_params_master.mHeight;

		procamp_paramsNine.size = int(procamp_params_master.sizeNine);
		procamp_paramsNine.rColour = procamp_params_master.rColourNine;
		procamp_paramsNine.gColour = procamp_params_master.gColourNine;
		procamp_paramsNine.bColour = procamp_params_master.bColourNine;
		procamp_paramsNine.positionX = int(procamp_params_master.positionX);
		procamp_paramsNine.positionY = int(procamp_params_master.positionY);
		procamp_paramsNine.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsNine.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsNine.m16f = procamp_params_master.m16f;
		procamp_paramsNine.mWidth = procamp_params_master.mWidth;
		procamp_paramsNine.mHeight = procamp_params_master.mHeight;

		if (procamp_params_master.numOutlines != 0) {
			procamp_paramsTen.size = int(procamp_params_master.sizeTen);
		}
		else {
			procamp_paramsTen.size = 0;
			procamp_params_master.sizeTen = 0;
		}
		procamp_paramsTen.rColour = procamp_params_master.rColourTen;
		procamp_paramsTen.gColour = procamp_params_master.gColourTen;
		procamp_paramsTen.bColour = procamp_params_master.bColourTen;
		procamp_paramsTen.positionX = int(procamp_params_master.positionX);
		procamp_paramsTen.positionY = int(procamp_params_master.positionY);
		procamp_paramsTen.mSrcPitch = procamp_params_master.mSrcPitch;
		procamp_paramsTen.mDstPitch = procamp_params_master.mDstPitch;
		procamp_paramsTen.m16f = procamp_params_master.m16f;
		procamp_paramsTen.mWidth = procamp_params_master.mWidth;
		procamp_paramsTen.mHeight = procamp_params_master.mHeight;

            
		//Set the arguments
		id<MTLDevice> device = (id<MTLDevice>)device_info.devicePV;

		id<MTLBuffer> inputBuffer = [[device newBufferWithBytes : &procamp_params
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];


		id<MTLBuffer> solidBuffer = [[device newBufferWithBytes : &procamp_params
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferTwo = [[device newBufferWithBytes : &procamp_paramsTwo
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferThree = [[device newBufferWithBytes : &procamp_paramsThree
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferFour = [[device newBufferWithBytes : &procamp_paramsFour
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferFive = [[device newBufferWithBytes : &procamp_paramsFive
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferSix = [[device newBufferWithBytes : &procamp_paramsSix
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferSeven = [[device newBufferWithBytes : &procamp_paramsSeven
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferEight = [[device newBufferWithBytes : &procamp_paramsEight
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferNine = [[device newBufferWithBytes : &procamp_paramsNine
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		id<MTLBuffer> solidBufferTen = [[device newBufferWithBytes : &procamp_paramsTen
			length : sizeof(ProcAmp2Params)
			options : MTLResourceStorageModeManaged]autorelease];

		// Launch the command
		id<MTLCommandQueue> queue = (id<MTLCommandQueue>)device_info.command_queuePV;
		id<MTLCommandBuffer> commandBuffer = [queue commandBuffer];
		id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
            
            
		id<MTLBuffer> src_metal_buffer = (id<MTLBuffer>)src_mem;
		id<MTLBuffer> im_metal_buffer = (id<MTLBuffer>)im_mem;
		id<MTLBuffer> im_metal_bufferTwo = (id<MTLBuffer>)im_memTwo;
		id<MTLBuffer> dst_metal_buffer = (id<MTLBuffer>)dst_mem;

		MTLSize threadsPerGroupSolid = { [metal_dataP->solid_pipeline threadExecutionWidth], 16, 1 };
		MTLSize numThreadgroupsSolid = { DivideRoundUp(procamp_params.mWidth, threadsPerGroupSolid.width), DivideRoundUp(procamp_params.mHeight, threadsPerGroupSolid.height), 1 };
            
        MTLSize threadsPerGroupSolid2 = { [metal_dataP->solid_pipelineTwo threadExecutionWidth], 16, 1 };
        MTLSize numThreadgroupsSolid2 = { DivideRoundUp(procamp_paramsTwo.mWidth, threadsPerGroupSolid2.width), DivideRoundUp(procamp_paramsTwo.mHeight, threadsPerGroupSolid2.height), 1 };
                                       
       MTLSize threadsPerGroupSolid3 = { [metal_dataP->solid_pipelineThree threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid3 = { DivideRoundUp(procamp_paramsThree.mWidth, threadsPerGroupSolid3.width), DivideRoundUp(procamp_paramsThree.mHeight, threadsPerGroupSolid3.height), 1 };
                                       
       MTLSize threadsPerGroupSolid4 = { [metal_dataP->solid_pipelineFour threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid4 = { DivideRoundUp(procamp_paramsFour.mWidth, threadsPerGroupSolid4.width), DivideRoundUp(procamp_paramsFour.mHeight, threadsPerGroupSolid4.height), 1 };
       
       MTLSize threadsPerGroupSolid5 = { [metal_dataP->solid_pipelineFive threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid5 = { DivideRoundUp(procamp_paramsFive.mWidth, threadsPerGroupSolid5.width), DivideRoundUp(procamp_paramsFive.mHeight, threadsPerGroupSolid5.height), 1 };
       
       MTLSize threadsPerGroupSolid6 = { [metal_dataP->solid_pipelineSix threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid6 = { DivideRoundUp(procamp_paramsSix.mWidth, threadsPerGroupSolid6.width), DivideRoundUp(procamp_paramsSix.mHeight, threadsPerGroupSolid6.height), 1 };
       
       MTLSize threadsPerGroupSolid7 = { [metal_dataP->solid_pipelineSeven threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid7 = { DivideRoundUp(procamp_paramsSeven.mWidth, threadsPerGroupSolid7.width), DivideRoundUp(procamp_paramsSeven.mHeight, threadsPerGroupSolid7.height), 1 };
       
       MTLSize threadsPerGroupSolid8 = { [metal_dataP->solid_pipelineEight threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid8 = { DivideRoundUp(procamp_paramsEight.mWidth, threadsPerGroupSolid8.width), DivideRoundUp(procamp_paramsEight.mHeight, threadsPerGroupSolid8.height), 1 };
       
       MTLSize threadsPerGroupSolid9 = { [metal_dataP->solid_pipelineNine threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid9 = { DivideRoundUp(procamp_paramsNine.mWidth, threadsPerGroupSolid9.width), DivideRoundUp(procamp_paramsNine.mHeight, threadsPerGroupSolid9.height), 1 };
       
       MTLSize threadsPerGroupSolid10 = { [metal_dataP->solid_pipelineTen threadExecutionWidth], 16, 1 };
       MTLSize numThreadgroupsSolid10 = { DivideRoundUp(procamp_paramsTen.mWidth, threadsPerGroupSolid10.width), DivideRoundUp(procamp_paramsTen.mHeight, threadsPerGroupSolid10.height), 1 };

		// SOLID COLOUR HANDLERS
		if (procamp_params_master.numOutlines > 1) {
			// solid
			[computeEncoder setComputePipelineState : metal_dataP->solid_pipeline] ;
			[computeEncoder setBuffer : src_metal_buffer offset : 0 atIndex : 0] ;
			[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 1] ;
			[computeEncoder setBuffer : solidBuffer offset : 0 atIndex : 2] ;
			[computeEncoder dispatchThreadgroups : numThreadgroupsSolid threadsPerThreadgroup : threadsPerGroupSolid] ;

			err = NSError2PFErr([commandBuffer error]);
		}
		else if (procamp_params_master.numOutlines == 1) {
			// solid
			[computeEncoder setComputePipelineState : metal_dataP->solid_pipeline] ;
			[computeEncoder setBuffer : src_metal_buffer offset : 0 atIndex : 0] ;
			[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
			[computeEncoder setBuffer : solidBuffer offset : 0 atIndex : 2] ;
			[computeEncoder dispatchThreadgroups : numThreadgroupsSolid threadsPerThreadgroup : threadsPerGroupSolid] ;
			[computeEncoder endEncoding] ;
			[commandBuffer commit] ;
            
			err = NSError2PFErr([commandBuffer error]);
			}
		if (!err) {


			// outline 2

			if (procamp_params_master.numOutlines > 2) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineTwo] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferTwo offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid2 threadsPerThreadgroup : threadsPerGroupSolid2] ;
				//[computeEncoder endEncoding] ;
				//[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 2) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineTwo] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferTwo offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid2 threadsPerThreadgroup : threadsPerGroupSolid2] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);

			}


			// outline 3
			if (procamp_params_master.numOutlines > 3) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineThree] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferThree offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid3 threadsPerThreadgroup : threadsPerGroupSolid3] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 3) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineThree] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferThree offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid3 threadsPerThreadgroup : threadsPerGroupSolid3] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}


			if (procamp_params_master.numOutlines > 4) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineFour] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferFour offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid4 threadsPerThreadgroup : threadsPerGroupSolid4] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 4) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineFour] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferFour offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid4 threadsPerThreadgroup : threadsPerGroupSolid4] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}



			if (procamp_params_master.numOutlines > 5) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineFive] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferFive offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid5 threadsPerThreadgroup : threadsPerGroupSolid5] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 5) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineFive] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferFive offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid5 threadsPerThreadgroup : threadsPerGroupSolid5] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}


			if (procamp_params_master.numOutlines > 6) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineSix] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferSix offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid6 threadsPerThreadgroup : threadsPerGroupSolid6] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 6) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineSix] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferSix offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid6 threadsPerThreadgroup : threadsPerGroupSolid6] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}


			if (procamp_params_master.numOutlines > 7) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineSeven] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferSeven offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid7 threadsPerThreadgroup : threadsPerGroupSolid7] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 7) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineSeven] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferSeven offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid7 threadsPerThreadgroup : threadsPerGroupSolid7] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}


			if (procamp_params_master.numOutlines > 8) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineEight] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferEight offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid8 threadsPerThreadgroup : threadsPerGroupSolid8] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 8) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineEight] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferEight offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid8 threadsPerThreadgroup : threadsPerGroupSolid8] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}


			if (procamp_params_master.numOutlines > 9) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineNine] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferNine offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid9 threadsPerThreadgroup : threadsPerGroupSolid9] ;
				err = NSError2PFErr([commandBuffer error]);
			}
			else if (procamp_params_master.numOutlines == 9) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineNine] ;
				[computeEncoder setBuffer : im_metal_bufferTwo offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferNine offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid9 threadsPerThreadgroup : threadsPerGroupSolid9] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}

			if (procamp_params_master.numOutlines == 10) {
				// solid
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineTen] ;
				[computeEncoder setBuffer : im_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferTen offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid10 threadsPerThreadgroup : threadsPerGroupSolid10] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}


			if (procamp_params_master.numOutlines == 0) {
				procamp_paramsTen.size = 0;
				[computeEncoder setComputePipelineState : metal_dataP->solid_pipelineTen] ;
				[computeEncoder setBuffer : src_metal_buffer offset : 0 atIndex : 0] ;
				[computeEncoder setBuffer : dst_metal_buffer offset : 0 atIndex : 1] ;
				[computeEncoder setBuffer : solidBufferTen offset : 0 atIndex : 2] ;
				[computeEncoder dispatchThreadgroups : numThreadgroupsSolid10 threadsPerThreadgroup : threadsPerGroupSolid10] ;
				[computeEncoder endEncoding] ;
				[commandBuffer commit] ;
				err = NSError2PFErr([commandBuffer error]);
			}

		}

		}
	#endif //HAS_METAL

	// Must free up allocated intermediate buffer
	ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_buffer));
	ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferTwo));
	//ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferThree));
	//ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferFour));
	//ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferFive));
	//ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferSix));
	//ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferSeven));
	//ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferEight));
	//ERR(gpu_suite->DisposeGPUWorld(in_dataP->effect_ref, intermediate_bufferNine));

	return err;
}


static PF_Err
SmartRender(
	PF_InData				*in_data,
	PF_OutData				*out_data,
	PF_SmartRenderExtra		*extraP,
	bool					isGPU)
{

	PF_Err			err		= PF_Err_NONE,
					err2 	= PF_Err_NONE;
	
	PF_EffectWorld	*input_worldP	= NULL, 
					*output_worldP  = NULL;

	// Parameters can be queried during render. In this example, we pass them from PreRender as an example of using pre_render_data.
	ProcAmp2ParamsMaster*infoP = reinterpret_cast<ProcAmp2ParamsMaster*>(extraP->input->pre_render_data);

	if (infoP) {
		ERR((extraP->cb->checkout_layer_pixels(	in_data->effect_ref, ALPHAOUTLINE_INPUT, &input_worldP)));
		//ERR((extraP->cb->checkout_layer_pixels(in_data->effect_ref, ALPHAOUTLINE_INPUT, &output_worldP)));
		ERR(extraP->cb->checkout_output(in_data->effect_ref, &output_worldP));

		AEFX_SuiteScoper<PF_WorldSuite2> world_suite = AEFX_SuiteScoper<PF_WorldSuite2>(in_data,
																				kPFWorldSuite,
																				kPFWorldSuiteVersion2,
																				out_data);
		PF_PixelFormat	pixel_format = PF_PixelFormat_INVALID;
		ERR(world_suite->PF_GetPixelFormat(input_worldP, &pixel_format));

		if(isGPU) {
			ERR(SmartRenderGPU(in_data, out_data, pixel_format, input_worldP, output_worldP, extraP, infoP));
		} else {
			ERR(SmartRenderCPU(in_data, out_data, pixel_format, input_worldP, output_worldP, extraP, infoP));
		}
		ERR2(extraP->cb->checkin_layer_pixels(in_data->effect_ref, ALPHAOUTLINE_INPUT));
	} else {
		return PF_Err_INTERNAL_STRUCT_DAMAGED;
	}
	return err;
}


static PF_Err
randomSeedChange(
	PF_InData* in_data,
	PF_OutData* out_data,
	PF_SmartRenderExtra* extra,
	PF_ParamDef* params[])
{

	PF_Err			err = PF_Err_NONE;


	PF_Pixel pixel;

	/*FilmScanInfo			*giP;
	AEFX_CLR_STRUCT(giP);
	giP = *(FilmScanInfo**)out_data->sequence_data;*/

	// if they changed the random seed
	if (params[ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURPALETTE]->u.bd.value == TRUE) {
		if (globalSeed != int(params[ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURSEED]->u.sd.value)) {
			globalSeed = int(params[ALPHAOUTLINE_OUTLINEPROPERTIES_RANDOMCOLOURSEED]->u.sd.value);
			pixel.red = vectorOfArrays[globalSeed][0].red;
			pixel.green = vectorOfArrays[globalSeed][0].green;
			pixel.blue = vectorOfArrays[globalSeed][0].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEONE_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEONE_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

			

			
			pixel.red = vectorOfArrays[globalSeed][1].red;
			pixel.green = vectorOfArrays[globalSeed][1].green;
			pixel.blue = vectorOfArrays[globalSeed][1].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETWO_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETWO_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;


		

			pixel.red = vectorOfArrays[globalSeed][2].red;
			pixel.green = vectorOfArrays[globalSeed][2].green;
			pixel.blue = vectorOfArrays[globalSeed][2].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETHREE_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETHREE_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

			
		

			pixel.red = vectorOfArrays[globalSeed][3].red;
			pixel.green = vectorOfArrays[globalSeed][3].green;
			pixel.blue = vectorOfArrays[globalSeed][3].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFOUR_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFOUR_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;


		

			pixel.red = vectorOfArrays[globalSeed][4].red;
			pixel.green = vectorOfArrays[globalSeed][4].green;
			pixel.blue = vectorOfArrays[globalSeed][4].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFIVE_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEFIVE_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

			pixel.red = vectorOfArrays[globalSeed][5].red;
			pixel.green = vectorOfArrays[globalSeed][5].green;
			pixel.blue = vectorOfArrays[globalSeed][5].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESIX_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESIX_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;


			pixel.red = vectorOfArrays[globalSeed][6].red;
			pixel.green = vectorOfArrays[globalSeed][6].green;
			pixel.blue = vectorOfArrays[globalSeed][6].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESEVEN_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINESEVEN_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;


			pixel.red = vectorOfArrays[globalSeed][7].red;
			pixel.green = vectorOfArrays[globalSeed][7].green;
			pixel.blue = vectorOfArrays[globalSeed][7].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEEIGHT_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINEEIGHT_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;


			pixel.red = vectorOfArrays[globalSeed][8].red;
			pixel.green = vectorOfArrays[globalSeed][8].green;
			pixel.blue = vectorOfArrays[globalSeed][8].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINENINE_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINENINE_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;


			pixel.red = vectorOfArrays[globalSeed][9].red;
			pixel.green = vectorOfArrays[globalSeed][9].green;
			pixel.blue = vectorOfArrays[globalSeed][9].blue;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETEN_COLOUR]->u.cd.value = pixel;
			params[ALPHAOUTLINE_OUTLINEPROPERTIES_OUTLINETEN_COLOUR]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

		}
	}



	return err;
}

extern "C" DllExport
PF_Err PluginDataEntryFunction(
	PF_PluginDataPtr inPtr,
	PF_PluginDataCB inPluginDataCallBackPtr,
	SPBasicSuite* inSPBasicSuitePtr,
	const char* inHostName,
	const char* inHostVersion)
{
	PF_Err result = PF_Err_INVALID_CALLBACK;

	result = PF_REGISTER_EFFECT(
		inPtr,
		inPluginDataCallBackPtr,
		"SDK_Invert_ProcAmp", // Name
		"ADBE SDK_Invert_ProcAmp", // Match Name
		"Sample Plug-ins", // Category
		AE_RESERVED_INFO); // Reserved Info

	return result;
}


PF_Err
EffectMain(
	PF_Cmd			cmd,
	PF_InData		*in_dataP,
	PF_OutData		*out_data,
	PF_ParamDef		*params[],
	PF_LayerDef		*output,
	void			*extra)
{
	PF_Err		err = PF_Err_NONE;
	
	try {
		switch (cmd) 
		{
			case PF_Cmd_ABOUT:
				err = About(in_dataP,out_data,params,output);
				break;
			case PF_Cmd_GLOBAL_SETUP:
				err = GlobalSetup(in_dataP,out_data,params,output);
				break;
			case PF_Cmd_PARAMS_SETUP:
				err = ParamsSetup(in_dataP,out_data,params,output);
				break;
			case PF_Cmd_GPU_DEVICE_SETUP:
				err = GPUDeviceSetup(in_dataP, out_data, (PF_GPUDeviceSetupExtra *)extra);
				break;
			case PF_Cmd_GPU_DEVICE_SETDOWN:
				err = GPUDeviceSetdown(in_dataP, out_data, (PF_GPUDeviceSetdownExtra *)extra);
				break;
			case PF_Cmd_RENDER:
				err = Render(in_dataP,out_data,params,output);
				break;
			case PF_Cmd_SMART_PRE_RENDER:
				err = PreRender(in_dataP, out_data, (PF_PreRenderExtra*)extra);
				break;
			case PF_Cmd_SMART_RENDER:
				err = SmartRender(in_dataP, out_data, (PF_SmartRenderExtra*)extra, false);
				break;
			case PF_Cmd_SMART_RENDER_GPU:
				err = SmartRender(in_dataP, out_data, (PF_SmartRenderExtra *)extra, true);
				break;
			case PF_Cmd_USER_CHANGED_PARAM:
				err = randomSeedChange(in_dataP, out_data, (PF_SmartRenderExtra*)extra, params);
				break;
		}
	} catch(PF_Err &thrown_err) {
		// Never EVER throw exceptions into AE.
		err = thrown_err;
	}
	return err;
}
