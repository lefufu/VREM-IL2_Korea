//
// debug shader for VREM : display depth or stencil buffer
//
// 2025/01 							Lefuneste.
//
// https://forum.dcs.world/topic/356128-reshade-vr-enhancer-mod-vrem/#comment-5503216

#include "ReShade.fxh"
#include "ReShadeUI.fxh"

#include "VREM.fxh"

//****************************************
// GUI

uniform int display_mode <
    ui_type = "combo";
    ui_label = "Mode";
    ui_tooltip = "Choose a texture to display";
    ui_category = "Debug Options";
    ui_items = 
    "Nothing\0"
	"Depth\0"
    "Stencil\0"
	"QV Resolution\0"
    ;
> = 0;

uniform float var_minmask <
    ui_type = "slider";
    ui_label = "mask min value";
    ui_tooltip = "mask min value";
   ui_category = "test";
    ui_min = 0.0;
    ui_max = 255.0;
    ui_step = 0.01;
> = 0.0;

uniform float var_maxmask <
    ui_type = "slider";
    ui_label = "mask max value";
    ui_tooltip = "mask max value";
   ui_category = "test";
    ui_min = 0.0;
    ui_max = 255.0;
    ui_step = 0.01;
> = 255.0;




uniform int bufferWidth < ui_type = "drag"; ui_label = "BUFFER Width"; ui_min = 0; ui_max = 4096; > = BUFFER_WIDTH;
uniform int bufferHeight < ui_type = "drag"; ui_label = "BUFFER Height"; ui_min = 0; ui_max = 4096; > = BUFFER_HEIGHT;

uniform int QVWidth < ui_type = "drag"; ui_label = "QV Width"; ui_min = 1076; ui_max = 1660; > = 1076;
uniform int QVHeight < ui_type = "drag"; ui_label = "QV Height"; ui_min = 1076; ui_max = 1420; > = 1076;

//****************************************
// code

// pixel shader
float3 Ps_VREM_Test(float4 position : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
	float2 textcoord2;
	
	float3 ori = tex2Dlod(ReShade::BackBuffer, float4(texcoord, 0.0, 0.0)).rgb;
	
	float3 output ;
	
	if (!display_mode)
	{
		return ori;
	}
		
	if (display_mode == 1)
	{
		float4 depth = tex2Dlod(DepthBuffer, float4(texcoord, 0, 0));
		output = float3(depth.x, 0, 0);
	}
	else if (display_mode == 2)
	{
	
		float2 coord2;
		//coord2.x = MSAAX * texcoord.x;
		//coord2.y = MSAAY * texcoord.y;
		float4 mask = tex2Dlod(StencilBuffer, float4(texcoord, 0, 0));
		float4 depth = tex2Dlod(DepthBuffer, float4(texcoord, 0, 0));
		int area = mak_value(mask, depth);
		
		float3 debug = tex2Dlod(ReShade::BackBuffer, float4(texcoord, 0.0, 0.0)).rgb;
		
		switch (area)
		{
			case AIRFRAME:
				debug.xyz = float3(0.5, 0.0, 0);
				break;
			
			case COCKPIT:
				debug.xyz = float3(1.0, 0.0, 0.0);
				break;
				
			case MIRROR:
				debug.xyz = float3(0.2, 0.2, 0.2);
				break;	
			
			case SKY:
				debug.xyz = float3(0, 0, 1.0);
				break;
			
			case WATER:
				debug.xyz = float3(0, 0, 0.5);
				break;
			
			case GROUND:
				debug.xyz = float3(0.0, 1.0, 0);
				break;
			
			case PLANE:
				debug.xyz = float3(1, 1, 0);
				break;
			case OBJECT:
				debug.xyz = float3(1, 0, 1);
				break;
				
			case TREE:
				debug.xyz = float3(0.2, 0.8, 0.0);
				break;	
			
			default:
				debug.xyz = float3(0, 0, 0);
				break;
		
		}
		
		
		output.xyz = debug.xyz;

			
	}
	else 
	{
		float2 size = tex2Dsize(StencilBuffer);
		if (size.x == QVWidth) 
		{
		ori.x += 1;
		output = ori;
		}
	}

	
	return output;
	
}


technique VREM_Test_masks
{
    pass
    {
		VertexShader = PostProcessVS;
        PixelShader = Ps_VREM_Test; 
    }
}
