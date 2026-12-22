// Original 2016 AuGL13.dll TerrainLitNoA.f.glsl pavement block.
// Shared by the legacy globe and ringworld terrain fragment shaders.
	// Pavement
	{
		int paveTileIndex = min(int(round(vertPaveType * 18)), 17);				// Tile index 0..17
		int junctionMode = int(round(vertRoadJunction.x));						// 0=none, 1=crosswalk, 2=L-corner, 3=road-to-slab, 4=hub
		float halfWidthA = abs(vertRoadPaint.w);
		float lengthA = abs(vertRoadPaint.z);
		bool inA = halfWidthA > 0.0
			&& abs(vertRoadPaint.x) <= halfWidthA
			&& vertRoadPaint.y >= 0.0 && vertRoadPaint.y <= lengthA;
		float halfWidthB = abs(vertRoadPaint2.w);
		float lengthB = abs(vertRoadPaint2.z);
		bool inB = junctionMode >= 1 && junctionMode <= 3
			&& halfWidthB > 0.0
			&& abs(vertRoadPaint2.x) <= halfWidthB
			&& vertRoadPaint2.y >= 0.0 && vertRoadPaint2.y <= lengthB;
		bool paintedRoad = (inA || inB) && (paveTileIndex == 3 || paveTileIndex == 4);
		bool isAsphalt = false;
		if(paintedRoad)
		{
			if(inA && inB)
			{
				// Mode 3 is street A + slab B: slab owns the overlap.
				// Modes 1/2 are street + street: concrete wins over asphalt so
				// mixed intersections have no seam across adjacent triangles.
				isAsphalt = junctionMode == 3
					? (vertRoadPaint2.w < 0.0)
					: (vertRoadPaint.w < 0.0 && vertRoadPaint2.w < 0.0);
			}
			else if(inA)
				isAsphalt = vertRoadPaint.w < 0.0;
			else
				isAsphalt = vertRoadPaint2.w < 0.0;
			paveTileIndex = isAsphalt ? 4 : 3;
		}
		paveHard = paveTileIndex <= 10;											// 2016 hard pavement is 0..10, see DaWorldLL::PavementHidesSnow.
		vec4 paveColor;
		if(paveTileIndex == 0)
			paveColor = texture(texPavement[0], terCoord3);
		else if(paveTileIndex == 1)
			paveColor = texture(texPavement[1], terCoord3);
		else if(paveTileIndex == 2)
			paveColor = texture(texPavement[2], terCoord3);
		else if(paveTileIndex == 3)
			paveColor = texture(texPavement[3], terCoord3);
		else if(paveTileIndex == 4)
			paveColor = texture(texPavement[4], terCoord3);
		else if(paveTileIndex == 5)
			paveColor = texture(texPavement[5], terCoord3);
		else if(paveTileIndex == 6)
			paveColor = texture(texPavement[6], terCoord3);
		else if(paveTileIndex == 7)
			paveColor = texture(texPavement[7], terCoord3);
		else if(paveTileIndex == 8)
			paveColor = texture(texPavement[8], terCoord3);
		else if(paveTileIndex == 9)
			paveColor = texture(texPavement[9], terCoord3);
		else if(paveTileIndex == 10)
			paveColor = texture(texPavement[10], terCoord3);
		else if(paveTileIndex == 11)
			paveColor = texture(texPavement[11], terCoord3);
		else if(paveTileIndex == 12)
			paveColor = texture(texPavement[12], terCoord3);
		else if(paveTileIndex == 13)
			paveColor = texture(texPavement[13], terCoord3);
		else if(paveTileIndex == 14)
			paveColor = texture(texPavement[14], terCoord3);
		else if(paveTileIndex == 15)
			paveColor = texture(texPavement[15], terCoord3);
		else if(paveTileIndex == 16)
			paveColor = texture(texPavement[16], terCoord3);
		else
			paveColor = texture(texPavement[17], terCoord3);

		// Compute screen-space derivatives uniformly before per-branch paint tests.
		float sideSoftA = max(fwidth(vertRoadPaint.x), .001);
		float alongSoftA = max(fwidth(vertRoadPaint.y), .001);
		float sideSoftB = max(fwidth(vertRoadPaint2.x), .001);
		float alongSoftB = max(fwidth(vertRoadPaint2.y), .001);
		float slabDistOutB = max(abs(vertRoadPaint2.x) - halfWidthB,
			max(-vertRoadPaint2.y, vertRoadPaint2.y - lengthB));
		float slabDistSoftB = max(fwidth(slabDistOutB), .001);

		if(paintedRoad)
		{
			const float RoadMarkerWidth = .25;
			const float SlabMarkerWidth = 1.;
			const float CrosswalkGap = 2.0;
			const float CrosswalkDepth = 8.0;
			const float CrosswalkCenterClear = 12.0;
			const float StopBarGap = 2.0;
			const float StopBarDepth = 3.0;
			const float StopBarCenterClear = 7.0;
			const float CurbInset = 3.0;
			const float ZebraPeriod = 5.0;
			const float ZebraHalfBar = 1.25;
			const vec3 YellowPaint = vec3(.95, .72, .08);
			const vec3 WhitePaint = vec3(.94, .94, .92);

			if(isAsphalt) paveColor.rgb *= .35;
			float yellowMask = 0.0;
			float whiteMask = 0.0;

			if(junctionMode == 0)
			{
				// Six-inch yellow paint, ten-foot dashes and twenty-foot gaps.
				// Streets use their centreline; slabs use an inset rectangle.
				float lineDistance = abs(vertRoadPaint.x);
				float along = vertRoadPaint.y;
				float dashPeriod = 30.0;
				bool paintFits = true;
				if(vertRoadPaint.z < 0.0)
				{
					vec2 halfSize = vec2(halfWidthA, lengthA * .5) - vec2(10.0);
					vec2 point = vec2(vertRoadPaint.x, vertRoadPaint.y - lengthA * .5);
					vec2 edge = abs(point) - halfSize;
					lineDistance = abs(max(edge.x, edge.y));
					// Walk the four edges from the bottom-left corner, so dash
					// phase remains continuous as it turns each corner.
					if(edge.x > edge.y)
						along = point.x >= 0.0 ? 2.0 * halfSize.x + point.y + halfSize.y
							: 4.0 * halfSize.x + 3.0 * halfSize.y - point.y;
					else
						along = point.y >= 0.0 ? 3.0 * halfSize.x + 2.0 * halfSize.y - point.x
							: point.x + halfSize.x;
					paintFits = all(greaterThan(halfSize, vec2(.25)));
					// Fit whole dash/gap repetitions around the closed border.
					float perimeter = max(4.0 * (halfSize.x + halfSize.y), 1.0);
					dashPeriod = perimeter / max(1.0, round(perimeter / 30.0));
				}
				float sideSoft = max(fwidth(lineDistance), .001);
				float alongSoft = max(fwidth(along), .001);
				float MarkerWidth = vertRoadPaint.z < 0.0 ? SlabMarkerWidth : RoadMarkerWidth;
				float stripe = paintFits ? 1.0 - smoothstep(MarkerWidth - sideSoft, MarkerWidth + sideSoft, lineDistance) : 0.0;
				float dashDistance = abs(mod(along + dashPeriod / 3.0, dashPeriod) - dashPeriod * .5) - dashPeriod / 6.0;
				float dash = 1.0 - smoothstep(-alongSoft, alongSoft, dashDistance);
				yellowMask = stripe * dash;
			}
			else if(junctionMode == 1)
			{
				// Two-road crossing (T / Y / + / angled): blank interior and zebra
				// crosswalks across every incoming arm outside the cross-road corridor.
				if(inA)
				{
					int flagsA = int(round(vertRoadJunction.y));
					bool armA = vertRoadPaint2.x < 0.0 ? (flagsA == 1 || flagsA == 3) : (flagsA == 2 || flagsA == 3);
					if(armA)
					{
						float distOutB = abs(vertRoadPaint2.x) - halfWidthB;
						float bandDistA = abs(distOutB - (CrosswalkGap + CrosswalkDepth * .5)) - CrosswalkDepth * .5;
						float bandMaskA = 1.0 - smoothstep(-sideSoftB, sideSoftB, bandDistA);
						float usableHalfA = max(halfWidthA - CurbInset, 0.0);
						float snappedHalfA = usableHalfA >= ZebraHalfBar
							? floor((usableHalfA - ZebraHalfBar) / ZebraPeriod) * ZebraPeriod + ZebraHalfBar
							: 0.0;
						float widthMaskA = snappedHalfA > 0.0
							? 1.0 - smoothstep(snappedHalfA - sideSoftA, snappedHalfA + sideSoftA, abs(vertRoadPaint.x))
							: 0.0;
						float barDistA = abs(mod(vertRoadPaint.x + ZebraPeriod * .5, ZebraPeriod) - ZebraPeriod * .5) - ZebraHalfBar;
						float barMaskA = 1.0 - smoothstep(-sideSoftA, sideSoftA, barDistA);
						float endMaskA = smoothstep(0.0, alongSoftA, vertRoadPaint.y - 1.0)
							* smoothstep(0.0, alongSoftA, lengthA - 1.0 - vertRoadPaint.y);
						whiteMask = max(whiteMask, bandMaskA * widthMaskA * barMaskA * endMaskA);

						float clearMaskA = smoothstep(-sideSoftB, sideSoftB, distOutB - CrosswalkCenterClear);
						float stripeA = 1.0 - smoothstep(RoadMarkerWidth - sideSoftA, RoadMarkerWidth + sideSoftA, abs(vertRoadPaint.x));
						float dashDistA = abs(mod(vertRoadPaint.y + 10.0, 30.0) - 15.0) - 5.0;
						float dashA = 1.0 - smoothstep(-alongSoftA, alongSoftA, dashDistA);
						yellowMask = max(yellowMask, stripeA * dashA * clearMaskA);
					}
				}
				if(inB)
				{
					int flagsB = int(round(vertRoadJunction.z));
					bool armB = vertRoadPaint.x < 0.0 ? (flagsB == 1 || flagsB == 3) : (flagsB == 2 || flagsB == 3);
					if(armB)
					{
						float distOutA = abs(vertRoadPaint.x) - halfWidthA;
						float bandDistB = abs(distOutA - (CrosswalkGap + CrosswalkDepth * .5)) - CrosswalkDepth * .5;
						float bandMaskB = 1.0 - smoothstep(-sideSoftA, sideSoftA, bandDistB);
						float usableHalfB = max(halfWidthB - CurbInset, 0.0);
						float snappedHalfB = usableHalfB >= ZebraHalfBar
							? floor((usableHalfB - ZebraHalfBar) / ZebraPeriod) * ZebraPeriod + ZebraHalfBar
							: 0.0;
						float widthMaskB = snappedHalfB > 0.0
							? 1.0 - smoothstep(snappedHalfB - sideSoftB, snappedHalfB + sideSoftB, abs(vertRoadPaint2.x))
							: 0.0;
						float barDistB = abs(mod(vertRoadPaint2.x + ZebraPeriod * .5, ZebraPeriod) - ZebraPeriod * .5) - ZebraHalfBar;
						float barMaskB = 1.0 - smoothstep(-sideSoftB, sideSoftB, barDistB);
						float endMaskB = smoothstep(0.0, alongSoftB, vertRoadPaint2.y - 1.0)
							* smoothstep(0.0, alongSoftB, lengthB - 1.0 - vertRoadPaint2.y);
						whiteMask = max(whiteMask, bandMaskB * widthMaskB * barMaskB * endMaskB);

						float clearMaskB = smoothstep(-sideSoftA, sideSoftA, distOutA - CrosswalkCenterClear);
						float stripeB = 1.0 - smoothstep(RoadMarkerWidth - sideSoftB, RoadMarkerWidth + sideSoftB, abs(vertRoadPaint2.x));
						float dashDistB = abs(mod(vertRoadPaint2.y + 10.0, 30.0) - 15.0) - 5.0;
						float dashB = 1.0 - smoothstep(-alongSoftB, alongSoftB, dashDistB);
						yellowMask = max(yellowMask, stripeB * dashB * clearMaskB);
					}
				}
			}
			else if(junctionMode == 2)
			{
				// L-corner: dashes meet sharply at the corner with no crosswalks.
				if(inA)
				{
					float clipA = vertRoadJunction.y;
					float keepA = clipA > 0.0
						? 1.0 - smoothstep(-alongSoftA, alongSoftA, vertRoadPaint.y - (clipA + RoadMarkerWidth))
						: smoothstep(-alongSoftA, alongSoftA, vertRoadPaint.y - ((-clipA) - RoadMarkerWidth));
					float stripeA = 1.0 - smoothstep(RoadMarkerWidth - sideSoftA, RoadMarkerWidth + sideSoftA, abs(vertRoadPaint.x));
					float dashDistA = abs(mod(vertRoadPaint.y + 10.0, 30.0) - 15.0) - 5.0;
					float dashA = 1.0 - smoothstep(-alongSoftA, alongSoftA, dashDistA);
					yellowMask = max(yellowMask, stripeA * dashA * keepA);
				}
				if(inB)
				{
					float clipB = vertRoadJunction.z;
					float keepB = clipB > 0.0
						? 1.0 - smoothstep(-alongSoftB, alongSoftB, vertRoadPaint2.y - (clipB + RoadMarkerWidth))
						: smoothstep(-alongSoftB, alongSoftB, vertRoadPaint2.y - ((-clipB) - RoadMarkerWidth));
					float stripeB = 1.0 - smoothstep(RoadMarkerWidth - sideSoftB, RoadMarkerWidth + sideSoftB, abs(vertRoadPaint2.x));
					float dashDistB = abs(mod(vertRoadPaint2.y + 10.0, 30.0) - 15.0) - 5.0;
					float dashB = 1.0 - smoothstep(-alongSoftB, alongSoftB, dashDistB);
					yellowMask = max(yellowMask, stripeB * dashB * keepB);
				}
			}
			else if(junctionMode == 3)
			{
				// Road-to-slab junction: street in A, slab in B.
				// Inside the slab, draw the slab border; on the street outside the slab,
				// place a white stop bar and stop the yellow centreline ahead of it.
				if(inB)
				{
					vec2 halfSize = vec2(halfWidthB, lengthB * .5) - vec2(10.0);
					vec2 point = vec2(vertRoadPaint2.x, vertRoadPaint2.y - lengthB * .5);
					vec2 edge = abs(point) - halfSize;
					float lineDistance = abs(max(edge.x, edge.y));
					float along;
					if(edge.x > edge.y)
						along = point.x >= 0.0 ? 2.0 * halfSize.x + point.y + halfSize.y
							: 4.0 * halfSize.x + 3.0 * halfSize.y - point.y;
					else
						along = point.y >= 0.0 ? 3.0 * halfSize.x + 2.0 * halfSize.y - point.x
							: point.x + halfSize.x;
					bool paintFits = all(greaterThan(halfSize, vec2(.25)));
					float perimeter = max(4.0 * (halfSize.x + halfSize.y), 1.0);
					float dashPeriod = perimeter / max(1.0, round(perimeter / 30.0));
					float sideSoft = max(fwidth(lineDistance), .001);
					float alongSoft = max(fwidth(along), .001);
					float stripe = paintFits ? 1.0 - smoothstep(SlabMarkerWidth - sideSoft, SlabMarkerWidth + sideSoft, lineDistance) : 0.0;
					float dashDistance = abs(mod(along + dashPeriod / 3.0, dashPeriod) - dashPeriod * .5) - dashPeriod / 6.0;
					float dash = 1.0 - smoothstep(-alongSoft, alongSoft, dashDistance);
					yellowMask = stripe * dash;
				}
				else if(inA)
				{
					float barDist = abs(slabDistOutB - (StopBarGap + StopBarDepth * .5)) - StopBarDepth * .5;
					float barMask = 1.0 - smoothstep(-slabDistSoftB, slabDistSoftB, barDist);
					float usableHalfA = max(halfWidthA - CurbInset, 0.0);
					float widthMaskA = usableHalfA > 0.0
						? 1.0 - smoothstep(usableHalfA - sideSoftA, usableHalfA + sideSoftA, abs(vertRoadPaint.x))
						: 0.0;
					float endMaskA = smoothstep(0.0, alongSoftA, vertRoadPaint.y - 1.0)
						* smoothstep(0.0, alongSoftA, lengthA - 1.0 - vertRoadPaint.y);
					whiteMask = barMask * widthMaskA * endMaskA;

					float clearMaskA = smoothstep(-slabDistSoftB, slabDistSoftB, slabDistOutB - StopBarCenterClear);
					float stripeA = 1.0 - smoothstep(RoadMarkerWidth - sideSoftA, RoadMarkerWidth + sideSoftA, abs(vertRoadPaint.x));
					float dashDistA = abs(mod(vertRoadPaint.y + 10.0, 30.0) - 15.0) - 5.0;
					float dashA = 1.0 - smoothstep(-alongSoftA, alongSoftA, dashDistA);
					yellowMask = stripeA * dashA * clearMaskA;
				}
			}
			else if(junctionMode == 4 && inA)
			{
				// 5+ way hub fallback: blank circular cutout + zebra crosswalks on arms.
				float hubRadius = vertRoadPaint2.z;
				float rHub = length(vertRoadPaint2.xy);
				float yHub = vertRoadJunction.z;
				int flagsA = int(round(vertRoadJunction.y));
				bool armA = vertRoadPaint.y < yHub ? (flagsA == 1 || flagsA == 3) : (flagsA == 2 || flagsA == 3);
				if(armA && rHub > hubRadius)
				{
					float distOutHub = abs(vertRoadPaint.y - yHub) - hubRadius;
					float bandDistA = abs(distOutHub - (CrosswalkGap + CrosswalkDepth * .5)) - CrosswalkDepth * .5;
					float bandMaskA = 1.0 - smoothstep(-alongSoftA, alongSoftA, bandDistA);
					float usableHalfA = max(halfWidthA - CurbInset, 0.0);
					float snappedHalfA = usableHalfA >= ZebraHalfBar
						? floor((usableHalfA - ZebraHalfBar) / ZebraPeriod) * ZebraPeriod + ZebraHalfBar
						: 0.0;
					float widthMaskA = snappedHalfA > 0.0
						? 1.0 - smoothstep(snappedHalfA - sideSoftA, snappedHalfA + sideSoftA, abs(vertRoadPaint.x))
						: 0.0;
					float barDistA = abs(mod(vertRoadPaint.x + ZebraPeriod * .5, ZebraPeriod) - ZebraPeriod * .5) - ZebraHalfBar;
					float barMaskA = 1.0 - smoothstep(-sideSoftA, sideSoftA, barDistA);
					float endMaskA = smoothstep(0.0, alongSoftA, vertRoadPaint.y - 1.0)
						* smoothstep(0.0, alongSoftA, lengthA - 1.0 - vertRoadPaint.y);
					whiteMask = bandMaskA * widthMaskA * barMaskA * endMaskA;

					float clearMaskA = smoothstep(-alongSoftA, alongSoftA, distOutHub - CrosswalkCenterClear);
					float stripeA = 1.0 - smoothstep(RoadMarkerWidth - sideSoftA, RoadMarkerWidth + sideSoftA, abs(vertRoadPaint.x));
					float dashDistA = abs(mod(vertRoadPaint.y + 10.0, 30.0) - 15.0) - 5.0;
					float dashA = 1.0 - smoothstep(-alongSoftA, alongSoftA, dashDistA);
					yellowMask = stripeA * dashA * clearMaskA;
				}
			}

			paveColor.rgb = mix(paveColor.rgb, YellowPaint, yellowMask);
			paveColor.rgb = mix(paveColor.rgb, WhitePaint, whiteMask);
		}
		// Combine pavement with terrain color.
		fragColor = mix(fragColor, paveColor, paveCover*paveColor.a);
	}

