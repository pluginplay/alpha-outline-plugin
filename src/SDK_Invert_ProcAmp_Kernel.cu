#ifndef SDK_INVERT_PROC_AMP
#	define SDK_INVERT_PROC_AMP

#	include "PrGPU/KernelSupport/KernelCore.h" //includes KernelWrapper.h
#	include "PrGPU/KernelSupport/KernelMemory.h"



#	if GF_DEVICE_TARGET_DEVICE

GF_KERNEL_FUNCTION(SolidOutlineKernel,
	((const GF_PTR(float4))(inSrc))
	((GF_PTR(float4))(outDst)),
	((int)(size))
	((float)(rColour))
	((float)(gColour))
	((float)(bColour))
	((int)(offsetX))
	((int)(offsetY))
	((int)(inSrcPitch))
	((int)(inDstPitch))
	((int)(in16f))
	((unsigned int)(inWidth))
	((unsigned int)(inHeight)),
	((uint2)(inXY)(KERNEL_XY)))
{
	if (inXY.x < inWidth && inXY.y < inHeight)
	{
		float4 mainPixel = ReadFloat4(inSrc, inXY.y * inSrcPitch + inXY.x, !!in16f);
		float4 outlinePixel = { bColour, gColour, rColour, 1.0f };
		if (mainPixel.w == 0.0f) {
			bool foundOpaque = false;
			int valX = inXY.x - size;
			int valY = inXY.y - size;

			for (int i = abs(valX); i <= inXY.x + size; i++) {
				for (int j = abs(valY); j <= inXY.y + size; j++) {
					if (i >= 0 && i < inWidth && j >= 0 && j < inHeight) {
						float4 currentPixel = ReadFloat4(inSrc, j * inSrcPitch + i, !!in16f);
						if (currentPixel.w == 1.0f) {
							foundOpaque = true;
							break;
						}
					}
				}
				if (foundOpaque) {
					break;
				}
			}
			if (foundOpaque) {
				WriteFloat4(outlinePixel, outDst, inXY.y * inDstPitch + inXY.x, !!in16f);
			}
			else {
				WriteFloat4(mainPixel, outDst, inXY.y * inDstPitch + inXY.x, !!in16f);
			}

		}
		else {
			WriteFloat4(mainPixel, outDst, inXY.y * inDstPitch + inXY.x, !!in16f);
		}
	}
}

GF_KERNEL_FUNCTION(InOutKernel,
	((const GF_PTR(float4))(inSrc))
	((GF_PTR(float4))(outDst)),
	((int)(inSrcPitch))
	((int)(inDstPitch))
	((int)(in16f))
	((unsigned int)(inWidth))
	((unsigned int)(inHeight)),
	((uint2)(inXY)(KERNEL_XY)))
{
	if (inXY.x < inWidth && inXY.y < inHeight)
	{
		float4 mainPixel = ReadFloat4(inSrc, inXY.y * inSrcPitch + inXY.x, !!in16f);

		WriteFloat4(mainPixel, outDst, inXY.y * inDstPitch + inXY.x, !!in16f);
	}
}

#	endif

#	if __NVCC__

void SolidOutline(
	float const* src,
	float* dst,
	int size,
	float rColour,
	float gColour,
	float bColour,
	int offsetX,
	int offsetY,
	unsigned int srcPitch,
	unsigned int dstPitch,
	int	is16f,
	unsigned int width,
	unsigned int height)
{
	dim3 blockDim(16, 16, 1);
	dim3 gridDim((width + blockDim.x - 1) / blockDim.x, (height + blockDim.y - 1) / blockDim.y, 1);


	SolidOutlineKernel << < gridDim, blockDim, 0 >> > ((float4 const*)src, (float4*)dst, size, rColour, gColour, bColour, offsetX, offsetY, srcPitch, dstPitch, is16f, width, height);

	cudaDeviceSynchronize();
}

void InOut(
	float const* src,
	float* dst,
	unsigned int srcPitch,
	unsigned int dstPitch,
	int	is16f,
	unsigned int width,
	unsigned int height)
{
	dim3 blockDim(16, 16, 1);
	dim3 gridDim((width + blockDim.x - 1) / blockDim.x, (height + blockDim.y - 1) / blockDim.y, 1);


	InOutKernel << < gridDim, blockDim, 0 >> > ((float4 const*)src, (float4*)dst, srcPitch, dstPitch, is16f, width, height);

	cudaDeviceSynchronize();
}

#	endif //GF_DEVICE_TARGET_HOST

#endif
