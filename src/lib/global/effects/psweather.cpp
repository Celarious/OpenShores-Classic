//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: psweather.cpp,v 1.22 2022/02/19 18:34:21 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "psweather.h"
//
#include "augleffects.h"

PsWeather::PsWeather() : AuParticleSystem()
{
	m_vWind	= AuPoint(0.0f,0.0f,0.0f);
	m_sphereConstraintLength = 0.0f;
	m_renderMethod = RENDER_METHOD_Snow;
}

PsWeather::~PsWeather()
{

}

void PsWeather::MoveParticle(auParticle* pParticle)
{
	// Update position with respect to velocity
	if(!m_tFix.IsIdentity())
	{
		pParticle->m_vCurPos = m_tFix.Project(pParticle->m_vCurPos);
		pParticle->m_vCurVel = m_tFix.ProjectVector(pParticle->m_vCurVel);
	}
	pParticle->m_vOldPos = pParticle->m_vCurPos;
	pParticle->m_vCurPos += (pParticle->m_vCurVel + m_vWind) * GetElapsedTime();

	// If sphere constraint is present then determine outcome of particle
	double distToViewer = pParticle->m_vCurPos.Length2();
	if(distToViewer <= m_sphereConstraintLength || distToViewer > pParticle->m_InitDist)
		pParticle->m_fInitTime -= GetLifeCycle();	// Particle needs to die next pass
}

void PsWeather::InitParticle(auParticle* pParticle)
{
	pParticle->m_vCurVel = m_gN * GetVelocity().z;
	if(GetVelocityVar() != 0)
		pParticle->m_vCurVel += GetRandomVector() * GetVelocityVar();
	pParticle->m_fInitTime = GetCurTime();
	pParticle->m_vCurPos = GetPosition();
	if(GetPositionVar() != 0)
	{
		// Offset the position by a random vector.
		AuPoint randv(GetRandomVector());
		randv.x *= GetPositionVar();
		randv.y *= GetPositionVar();
		randv.z = (randv.z * GetPositionVar()/2) + GetPositionVar();	// Move up, with variance, so first snow layer is not flat.
		pParticle->m_vCurPos += randv;
	}
	if(!m_tNew.IsIdentity())
		pParticle->m_vCurPos = m_tNew.Project(pParticle->m_vCurPos);
	double distToViewer = pParticle->m_vCurPos.Length2();
	if(distToViewer < m_sphereConstraintLength)
	{
		double l = sqrt(m_sphereConstraintLength) + 1;
		pParticle->m_vCurPos.Unit(l);
	}
	pParticle->m_InitDist = pParticle->m_vCurPos.Length2();	// Particle is killed when it moves farther away than it started.
	pParticle->m_vOldPos = pParticle->m_vCurPos;
}

int PsWeather::Update()
{
	AdvanceTimer();

	const bool hasFix = !m_tFix.IsIdentity();
	const float dt = GetElapsedTime();
	const float curTime = GetCurTime();
	const float lifeCycle = GetLifeCycle();
	const float sphereConstraint = m_sphereConstraintLength;
	const AuPoint wind = m_vWind;

	int i = 0;
	while(i < m_Particles.size())
	{
		WeatherParticle& p = m_Particles[i];
		if(curTime - p.initTime >= lifeCycle)
		{
			m_Particles[i] = m_Particles.last();
			m_Particles.resize(m_Particles.size() - 1);
			continue;
		}

		if(hasFix)
		{
			p.curPos = m_tFix.Project(p.curPos);
			p.curVel = m_tFix.ProjectVector(p.curVel);
		}
		p.oldPos = p.curPos;
		p.curPos += (p.curVel + wind) * dt;

		const double distToViewer = p.curPos.Length2();
		if(distToViewer <= sphereConstraint || distToViewer > p.initDist)
		{
			m_Particles[i] = m_Particles.last();
			m_Particles.resize(m_Particles.size() - 1);
			continue;
		}
		++i;
	}

	if(ShouldReleaseParticles())
	{
		const int maxParticles = int(GetMaxParticles());
		const int numToRelease = int(GetNumToRelease());
		if(m_Particles.capacity() < maxParticles)
			m_Particles.reserve(maxParticles);

		const bool hasNew = !m_tNew.IsIdentity();
		const AuPoint basePos = GetPosition();
		const AuPoint baseVel = m_gN * GetVelocity().z;
		const float velVar = GetVelocityVar();
		const float posVar = GetPositionVar();
		const double minConstraintLen = sphereConstraint > 0.f ? std::sqrt(double(sphereConstraint)) + 1.0 : 0.0;

		for(int n = 0; n < numToRelease && m_Particles.size() < maxParticles; ++n)
		{
			WeatherParticle p;
			p.curVel = baseVel;
			if(velVar != 0.f)
				p.curVel += GetRandomVector() * velVar;
			p.initTime = curTime;
			p.curPos = basePos;
			if(posVar != 0.f)
			{
				AuPoint randv(GetRandomVector());
				randv.x *= posVar;
				randv.y *= posVar;
				randv.z = (randv.z * posVar * 0.5) + posVar;	// Move up, with variance, so first snow layer is not flat.
				p.curPos += randv;
			}
			if(hasNew)
				p.curPos = m_tNew.Project(p.curPos);
			if(p.curPos.Length2() < sphereConstraint)
				p.curPos.Unit(minConstraintLen);
			p.initDist = float(p.curPos.Length2());	// Particle is killed when it moves farther away than it started.
			p.oldPos = p.curPos;
			m_Particles.append(p);
		}
	}

	SetActiveCount(static_cast<unsigned long>(m_Particles.size()));
	return 1;
}

void PsWeather::Render(const AuMatrix4x4& projection, const AuMatrix4x4& model, AuGLEffects& re, float scale)
{
	Q_UNUSED(scale);
	const int count = m_Particles.size();
	if(count == 0)
		return;

	const bool cull = re.FrustumCulling();
	const AuViewFrustum frustum(projection * model);
	const WeatherParticle* particles = m_Particles.constData();
	m_VisiblePositions.resize(0);

	if(m_renderMethod == RENDER_METHOD_Snow || m_renderMethod == RENDER_METHOD_Snow_Ringworld)
	{
		// Snow is billboarded in eye space, so include all four corners in its radius.
		const double flakeRadius = qAbs(GetSize()) * .707107;
		if(m_VisiblePositions.capacity() < count)
			m_VisiblePositions.reserve(count);
		for(int i = 0; i < count; ++i)
		{
			const AuPoint& pos = particles[i].curPos;
			if(cull)
			{
				if(!frustum.IntersectsSphere(pos, flakeRadius))
					continue;
			}
			else if(model.Project(pos).z >= 0)
				continue;

			m_VisiblePositions.append(QVector4D(float(pos.x), float(pos.y), float(pos.z), 1.f));
		}
		re.GLSL().DrawSnowflakes(m_VisiblePositions);
	}
	else if(m_renderMethod == RENDER_METHOD_Rain)
	{
		// Bound each streak's half-length once per frame instead of calling sqrt per raindrop.
		const double streakHalfLen = (std::abs(double(GetVelocity().z)) + double(GetVelocityVar()) + m_vWind.Length())
				* double(GetElapsedTime()) * 0.5 + 1.5;
		if(m_VisiblePositions.capacity() < count * 2)
			m_VisiblePositions.reserve(count * 2);
		for(int i = 0; i < count; ++i)
		{
			const AuPoint& curPos = particles[i].curPos;
			const AuPoint& oldPos = particles[i].oldPos;
			if(cull)
			{
				const AuPoint mid((curPos.x + oldPos.x) * 0.5, (curPos.y + oldPos.y) * 0.5, (curPos.z + oldPos.z) * 0.5);
				if(!frustum.IntersectsSphere(mid, streakHalfLen))
					continue;
			}
			else if(model.Project(curPos).z >= 0 && model.Project(oldPos).z >= 0)
				continue;

			m_VisiblePositions.append(QVector4D(float(oldPos.x), float(oldPos.y), float(oldPos.z), 1.f));
			m_VisiblePositions.append(QVector4D(float(curPos.x), float(curPos.y), float(curPos.z), 1.f));
		}

		re.GLSL().DrawRainStreaks(m_VisiblePositions);
	}
}
