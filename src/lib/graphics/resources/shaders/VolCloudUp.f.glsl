// Copyright (c) 2026 OpenShores

#version 150

uniform sampler2D						texCloud;
uniform sampler2D						texDist;
uniform sampler2D						texDepth;
uniform vec3							camF;
uniform vec3							camR;
uniform vec3							camU;
uniform vec2							tanHalf;
uniform vec2							depthP;
uniform float							fade;

in vec2									vertUV;

out vec4								fragColor;

void main()
{
	ivec2 size = textureSize(texCloud, 0);
	vec2 f = vertUV*vec2(size) - .5;
	ivec2 i = ivec2(floor(f));
	f -= vec2(i);
	vec4 c4[4];
	for(int k=0; k<4; k++)
		c4[k] = texelFetch(texCloud, clamp(i + ivec2(k & 1, k >> 1), ivec2(0), size - 1), 0);
	if(c4[0] == vec4(0.) && c4[1] == vec4(0.) && c4[2] == vec4(0.) && c4[3] == vec4(0.))
		discard;
	vec3 d = normalize(camF + camR*(vertUV.x*2. - 1.)*tanHalf.x + camU*(vertUV.y*2. - 1.)*tanHalf.y);
	float sceneDist = 1e7;
	float z = texture(texDepth, vertUV).r;
	if(z < 1.)
	{
		sceneDist = depthP.y/(z*2. - 1. + depthP.x)/dot(d, camF);
	}
	vec4 sum = vec4(0.);
	float weight = 0.;
	vec4 nearestS = vec4(0.);
	float nearestD = 1e20;
	for(int y=0; y<2; y++)
		for(int x=0; x<2; x++)
		{
			ivec2 p = clamp(i + ivec2(x, y), ivec2(0), size - 1);
			vec2 dists = texelFetch(texDist, p, 0).rg;
			float cd = dists.r;
			float sd = dists.g;
			vec4 s = c4[y*2 + x];
			// Do not bleed a distant cloud onto a closer foreground surface (e.g., thin or dithered foliage).
			if(sceneDist < 1e6 && s.a > 0. && cd > sceneDist)
				continue;
			float diff = abs(log(max(sd, 1.)) - log(max(sceneDist, 1.)));
			float w = (x == 1 ? f.x : 1. - f.x)*(y == 1 ? f.y : 1. - f.y)/(.002 + diff*diff*40.);
			sum += s*w;
			weight += w;
			if(diff < nearestD)
			{
				nearestD = diff;
				nearestS = s;
			}
		}
	if(weight <= 1e-5 && nearestD >= 1e19)
		discard;
	fragColor = (weight > 1e-5 ? sum/weight : nearestS)*fade;
}
