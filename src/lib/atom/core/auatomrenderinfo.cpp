//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: auatomrenderinfo.cpp,v 1.8 2022/02/19 17:39:00 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "auatomrenderinfo.h"
//
#include "au3dsglsl.h"
#include "auglmodel.h"
#include "auglobal.h"
#include "auether.h"
#include "auglmodelmaker.h"
#include "daatomlist.h"
#include "ausound.h"
#include "dacreature.h"
#include "dalegacycity.h"
#include "danpc.h"
#include "daperson.h"
#include "dasc.h"
#include "daworldll.h"
#include <cmath>
#include <QElapsedTimer>
#include <QScopedValueRollback>

void AuAtomRenderInfo::ClearSceneDevicePreparation()
{
	m_DeviceRoot = AuId();
	m_DeviceQueue.clear();
	m_DeviceQueued.clear();
}

void AuAtomRenderInfo::QueueSceneDeviceChildren(const DaAtom& atom)
{
	DaAtomList children;
	atom.ListNormalSubatoms(children);
	for(const DaAtom* child : children)
		if(!m_DeviceQueued.contains(child->Id()))
		{
			m_DeviceQueued.insert(child->Id());
			m_DeviceQueue.enqueue(child->Id());
		}
}

bool AuAtomRenderInfo::PrepareSceneDevices(DaAtom& root, AuEther& ether)
{
	if(m_DeviceRoot != root.Id()) ClearSceneDevicePreparation();
	if(m_DeviceQueue.isEmpty())
	{
		m_DeviceRoot = root.Id();
		m_DeviceQueued.clear();
		m_DeviceQueued.insert(root.Id());
		m_DeviceQueue.enqueue(root.Id());
	}
	QScopedValueRollback<bool> preparing(m_PreparingSceneDevices, true);
	QSet<AuId> attempted;
	QElapsedTimer budget;
	budget.start();
	re->BeginSceneDeviceFrame();
	while(!m_DeviceQueue.isEmpty() && budget.nsecsElapsed() < 4000000)
	{
		const AuId id = m_DeviceQueue.head();
		if(attempted.contains(id)) break; // Poll each pending resource at most once per frame.
		m_DeviceQueue.dequeue();
		attempted.insert(id);
		DaAtom* atom = id == root.Id() ? &root : ether.FindNormalAtom(id);
		if(!atom) continue;
		// A queued child may have moved to a different environment since the last frame.
		const DaAtom* ancestor = atom;
		while(ancestor && ancestor != &root) ancestor = ancestor->Parent();
		if(!ancestor) continue;
		re->BeginSceneDeviceObject();
		m_DeviceObjectPending = false;
		atom->CreateDeviceObjects(*this);
		const bool texturesReady = re->EndSceneDeviceObject();
		if(!texturesReady || m_DeviceObjectPending) m_DeviceQueue.enqueue(id);
	}
	if(!m_DeviceQueue.isEmpty())
	{
		mm.DeferLegacySceneWork();
		return false;
	}
	return true;
}

struct AuAtomRenderInfo::WorldNpcView
{
	AuPoint eye;
	AuMatrix4x4 clip;
	QVector<QSharedPointer<const DaLegacyCity::NpcOcclusionFrame> > cities;
};

namespace
{
bool OutsideClipBounds(const AuBox& bounds, const AuMatrix4x4& clip)
{
	const double* matrix = clip.GLMatrix();
	unsigned outside = 0x3f;
	for(const AuPoint& point : bounds.m_fCorners)
	{
		const double x = matrix[0]*point.x + matrix[4]*point.y + matrix[8]*point.z + matrix[12];
		const double y = matrix[1]*point.x + matrix[5]*point.y + matrix[9]*point.z + matrix[13];
		const double z = matrix[2]*point.x + matrix[6]*point.y + matrix[10]*point.z + matrix[14];
		const double w = matrix[3]*point.x + matrix[7]*point.y + matrix[11]*point.z + matrix[15];
		if(!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(w)) return false;
		const double allowance = .1 * std::abs(w);
		unsigned planes = 0;
		if(x < -w - allowance) planes |= 1;
		if(x > w + allowance) planes |= 2;
		if(y < -w - allowance) planes |= 4;
		if(y > w + allowance) planes |= 8;
		if(z < -w - allowance) planes |= 16;
		if(z > w + allowance) planes |= 32;
		outside &= planes;
	}
	return outside != 0;
}
}

void AuAtomRenderInfo::BeginLegacyNpcFrame(const AuMatrix4x4& projection,
	const AuMatrix4x4& camera, const DaPerson* scene)
{
	m_NpcScene = scene;
	m_NpcProjection = projection;
	m_NpcCamera = scene ? camera * scene->EnvTransform().Inverse() : camera;
	m_NpcViews.clear();
	m_WorldNpcViews.clear();
	m_NpcResults.clear();
}

bool AuAtomRenderInfo::HasLegacyNpcViews(const DaPerson* scene) const
{
	return m_NpcScene == scene && (!m_NpcViews.isEmpty() || !m_WorldNpcViews.isEmpty());
}

bool AuAtomRenderInfo::LegacyNpcVisible(const DaCreature& creature, bool forShadow) const
{
	if(!m_NpcScene || creature.IsMini() || &creature == m_NpcScene
		|| !dynamic_cast<const DaNpc*>(&creature)) return true;
	if(creature.AgentEntity() || creature.IsAnyConditionVisible()
		|| (creature.EffectsOnClient() && !creature.EffectsOnClient()->m_Effects.isEmpty())) return true;

	const DaSc* ship = nullptr;
	for(const DaAtom* parent = creature.Parent(); parent; parent = parent->Parent())
	{
		if(parent->IsMini()) return true;
		ship = dynamic_cast<const DaSc*>(parent);
		if(ship && ship->IsLegacyDebug()) break;
		ship = nullptr;
		if(parent->CanRenderEnvironment()) break;
	}
	if(ship)
	{
		if(IsViewTopDown() && !forShadow) return true;
		AuMatrix4x4 creatureToShip;
		if(!creature.GetTransformRelativeToParent(creatureToShip, ship)) return true;
		auto view = m_NpcViews.constFind(ship);
		if(view == m_NpcViews.cend())
		{
			// Match RenderEnvironment and CollectModelMatrices, including the
			// viewer-relative origin and ancestor multiplication order.
			QVector<const DaAtom*> ancestors;
			const DaAtom* environment = m_NpcScene->FindEnvironmentAtom();
			const DaAtom* parent = ship;
			for(; parent && parent != environment; parent = parent->Parent()) ancestors.append(parent);
			if(!environment || parent != environment) return true;
			AuMatrix4x4 model = m_NpcCamera;
			for(int index = ancestors.size() - 1; index >= 0; --index) model = model * ancestors[index]->Transform();
			NpcView prepared;
			prepared.eye = model.UnProject(0, 0, 0);
			prepared.clip = m_NpcProjection * model;
			m_NpcViews.insert(ship, prepared);
			view = m_NpcViews.constFind(ship);
		}
		// Keep a generous occupied/adjacent compartment allowance.
		if(creatureToShip.Translation().Distance2(view->eye) <= 16 * 16) return true;
		auto cached = m_NpcResults.find(&creature);
		if(cached != m_NpcResults.end() && cached->transform == creatureToShip)
		{
			if(forShadow && cached->hasShadow) return cached->shadowVisible;
			if(!forShadow && cached->hasVisible) return cached->visible;
		}
		AuBox bounds;
		if(!creature.LegacyStandingExtents(bounds)) return true;
		bounds.Transform(creatureToShip);
		const bool occluded = (!forShadow && OutsideClipBounds(bounds, view->clip))
			|| ship->LegacyNpcOccluded(bounds, view->eye);
		NpcResult& result = m_NpcResults[&creature];
		if(!(result.transform == creatureToShip)) { result = NpcResult(); result.transform = creatureToShip; }
		if(forShadow) { result.shadowVisible = !occluded; result.hasShadow = true; }
		else { result.visible = !occluded; result.hasVisible = true; }
		return !occluded;
	}

	if(!g_Au.IsLegacyGeneration()) return true;
	const DaWorldLL* world = dynamic_cast<const DaWorldLL*>(creature.Parent());
	if(!world) return true;

	auto viewIt = m_WorldNpcViews.constFind(world);
	if(viewIt == m_WorldNpcViews.cend())
	{
		QVector<const DaAtom*> ancestors;
		const DaAtom* environment = m_NpcScene->FindEnvironmentAtom();
		const DaAtom* parent = world;
		for(; parent && parent != environment; parent = parent->Parent()) ancestors.append(parent);
		if(!environment || parent != environment) return true;
		AuMatrix4x4 model = m_NpcCamera;
		for(int index = ancestors.size() - 1; index >= 0; --index) model = model * ancestors[index]->Transform();
		QSharedPointer<WorldNpcView> prepared(new WorldNpcView);
		prepared->eye = model.UnProject(0, 0, 0);
		prepared->clip = m_NpcProjection * model;
		const bool frustumCull = re && re->FrustumCulling();
		DaAtomList subs;
		world->ListNormalSubatoms(subs);
		for(const DaAtom* atom : subs)
		{
			const DaLegacyCity* city = dynamic_cast<const DaLegacyCity*>(atom);
			if(!city) continue;
			if(city->Transform().Translation().Distance2(prepared->eye) > 15000.0 * 15000.0) continue;
			const auto cityFrame = city->PrepareLegacyNpcOcclusion(*world, prepared->eye, prepared->clip, frustumCull);
			if(cityFrame) prepared->cities.append(cityFrame);
		}
		m_WorldNpcViews.insert(world, prepared);
		viewIt = m_WorldNpcViews.constFind(world);
	}
	const WorldNpcView& view = *viewIt.value();
	const AuMatrix4x4 creatureToWorld = creature.Transform();
	auto cached = m_NpcResults.find(&creature);
	if(cached != m_NpcResults.end() && cached->transform == creatureToWorld)
	{
		if(forShadow && cached->hasShadow) return cached->shadowVisible;
		if(!forShadow && cached->hasVisible) return cached->visible;
	}

	AuBox bounds;
	if(!creature.LegacyStandingExtents(bounds)) return true;
	bounds.Transform(creatureToWorld);
	AuPoint bmin, bmax;
	bounds.GetMinMax(bmin, bmax);
	const AuPoint npcCenter = (bmin + bmax) * 0.5;

	bool visible = true;
	if(!forShadow && !IsViewTopDown() && re && re->FrustumCulling()
		&& npcCenter.Distance2(view.eye) > 16.0 * 16.0
		&& OutsideClipBounds(bounds, view.clip))
		visible = false;

	if(visible && !view.cities.isEmpty())
	{
		const bool checkWalls = !forShadow && !IsViewTopDown();
		for(const auto& cityFrame : view.cities)
		{
			if(DaLegacyCity::LegacyNpcOccluded(*cityFrame, bounds, npcCenter, view.eye, checkWalls))
			{
				visible = false;
				break;
			}
		}
	}

	NpcResult& result = m_NpcResults[&creature];
	if(!(result.transform == creatureToWorld)) { result = NpcResult(); result.transform = creatureToWorld; }
	if(forShadow)
	{
		result.shadowVisible = visible;
		result.hasShadow = true;
		if(!visible) { result.visible = false; result.hasVisible = true; }
	}
	else
	{
		result.visible = visible;
		result.hasVisible = true;
		if(visible) { result.shadowVisible = true; result.hasShadow = true; }
	}
	return visible;
}

AuAtomRenderInfo::AuAtomRenderInfo(QOpenGLWidget* pglw, AuSound* pal, AuGLModelMaker& pmm, AuGLModelCache& mc,
		const QFont& atomFont) : al(pal), font(atomFont), glw(pglw), mm(pmm), m_ModelCache(mc)
{
	m_AnchorPart = 0;
	fade = 0;
	m_DesignerObjectIsolate = false;
	m_DesignerObjectMode = false;
	m_DesignerShowBacks = true;
	m_DesignerShowEdges = true;
	m_DesignerShowFaces = true;
	m_DesignerShowGround = false;
	m_DesignerShowSkyBox = true;
	m_Drag = false;
	m_DragCopy = false;
	m_DragPart = 0;
	m_ShowHUD = true;
	m_ShowPaths = false;
	m_TopViewInfo = VI_None;
	m_ViewAlt = 300;
	m_ViewAngle1st = 0;
	m_ViewAngle3rd = 20.f * DEG2RADf;
	m_ViewDist1st = 0;
	m_ViewDist3rd = 10.f;
	m_ViewMode = VM_FirstPerson;
	re = 0;
	textBrightness = 0;
	viewDeck = 0;
}

AuAtomRenderInfo::~AuAtomRenderInfo()
{
	if(re)
		delete re;
}

void AuAtomRenderInfo::InitializeGL(bool starMapOnly)
{
	if(!re)
		re = new AuGLEffects;

	/*DHH
	if(audioToo)
	{
		re->InitializeAudio();

		// Configure custom sound overrides and gain using current global settings.
		for(int s=SOUND_None+1; s < SOUND_Count; s++)
		{
			SOUND_EFFECT sound = (SOUND_EFFECT)s;
			AuGLSoundOverride sndOver;
			if(g_Au.SoundOverride(sound, sndOver))
				re->SetSoundOverride(sound, sndOver);

			float gain = g_Au.SoundGain(sound);
			re->SetSoundGain(sound, gain);
		}
	}
	*/

	re->InitializeGL(g_Au.MaxLights(), starMapOnly);
}

void AuAtomRenderInfo::DragStart(const AuPoint& dragRef, const AuMatrix4x4& designPlane)
{
	m_Drag = true;

	// Drag plane is parallel to the design plane, but it is centered at the drag reference. That way the drag reference moves
	// logically and doesn't jump around.
	m_DragPlane.LoadIdentity();
	m_DragPlane.Translate(dragRef);
	m_DragPlane.Rotate(designPlane.GetRotation());
}

void AuAtomRenderInfo::DragEnd()
{
	m_Drag = false;

	m_DragCopy = false;
	m_DragT.LoadIdentity();
}

QString AuAtomRenderInfo::TopViewInfoName() const
{
	switch(TopViewInfo())
	{
	case VI_None:
		return QObject::tr("No Overlay");
	case VI_RocksAll:
		return QObject::tr("Minerals");
	case VI_RocksSome:
		return QObject::tr("Uncommon Minerals\nStone, Ice and Eludium Omitted");
	case VI_Plants:
		return QObject::tr("Vegetation\nLarge = Tree, Small = Shrub");
	case VI_Buildings:
		return QObject::tr("Buildings");
	case VI_Roads:
		return QObject::tr("Roads and Landscaping");
	case VI_Flags:
		return QObject::tr("Flags");
	case VI_CityNames:
		return QObject::tr("City Names");
	}
	return QObject::tr("Overlay %1?").arg(TopViewInfo());
}

// The texture returned is flipped in Y, for sprites.
GLuint AuAtomRenderInfo::CommodityTextureF(COMMODITYID cid) const
{
	QHash<COMMODITYID, GLuint>::iterator ti = m_CommodityTextures.find(cid);
	if(ti == m_CommodityTextures.end())
	{
		QImage bmcid(g_Au.CommodityBitmapName((COMMODITYID)cid));
		if(bmcid.isNull())
		{
			qWarning() << "error: AuAtomRenderInfo::CommodityTexture failed to load commodity bitmap" << cid
				<< g_Au.CommodityBitmapName(cid);
			return 0;
		}
		QImage bmt(bmcid.width()+2, bmcid.height()+2, QImage::Format_ARGB32);
		if(bmt.isNull())
			return 0;
		bmt.fill(Qt::transparent);

		QPainter p(&bmt);
		p.translate(0,bmcid.height()+2);		// The bitmap must be drawn up-side-down to appear right-side-up on sprites.
		p.scale(1,-1);
		p.drawImage(1,1, bmcid);
		p.end();

		QString sid = QString("CID%1").arg(cid);
		GLuint tid = re->CreateTextureFromBitmap(STATIC_TEXTURE_ID, sid, bmt);
		if(!tid)
			return 0;
		ti = m_CommodityTextures.insert(cid, tid);
	}
	return *ti;
}

// The texture returned is NOT flipped in Y.
GLuint AuAtomRenderInfo::CommodityTextureN(COMMODITYID cid) const
{
	QHash<COMMODITYID, GLuint>::iterator ti = m_CommodityTexturesN.find(cid);
	if(ti == m_CommodityTexturesN.end())
	{
		QImage bmcid(g_Au.CommodityBitmapName((COMMODITYID)cid));
		if(bmcid.isNull())
		{
			qWarning() << "error: AuAtomRenderInfo::CommodityTextureN failed to load commodity bitmap" << cid
				<< g_Au.CommodityBitmapName(cid);
			return 0;
		}
		QImage bmt(bmcid.width()+2, bmcid.height()+2, QImage::Format_ARGB32);
		if(bmt.isNull())
			return 0;
		bmt.fill(Qt::transparent);

		QPainter p(&bmt);
		p.drawImage(1,1, bmcid);
		p.end();

		QString sid = QString("CIDN%1").arg(cid);
		GLuint tid = re->CreateTextureFromBitmap(STATIC_TEXTURE_ID, sid, bmt);
		if(!tid)
			return 0;
		ti = m_CommodityTexturesN.insert(cid, tid);
	}
	return *ti;
}

Au3dsGLSLModelInstance* AuAtomRenderInfo::CreateBodyModelGLSL(const QString& fileName, AuPoint& min, AuPoint& max, bool bLightsOn,
		const Au3dsGLSLModelDefinition& modelDef)
{
	return m_ModelCache.CreateBodyModel(*re, fileName, min, max, bLightsOn, modelDef.m_rScale, modelDef.m_rOverallScale,
		modelDef.m_iPrevBone,
		modelDef.m_iThisBone, modelDef.m_iNextBone, modelDef.m_pOffset, modelDef.m_ruLength, modelDef.m_ruThickness,
		modelDef.m_rlLength, modelDef.m_rlThickness, modelDef.m_rhwLength, modelDef.m_fTColor, modelDef.m_fTShininess,
		modelDef.m_fBColor, modelDef.m_fBShininess, modelDef.m_fGlow, modelDef.m_fGlowdim, modelDef.m_bCreate, modelDef.m_bSkip,
		modelDef.m_bArrangement, modelDef.m_idestBlendFunc);
}

AuGLModelInstance* AuAtomRenderInfo::CreateModelGLSL(const QString& fileName, bool bLightsOn, double scale)
{
	return m_ModelCache.CreateModel(fileName, *re, bLightsOn, scale);
}

void AuAtomRenderInfo::CreatePatchedModelGLSL(Au3dsGLSLModelInstance* pm)
{
	m_ModelCache.CreatePatchedModel(*re, pm);
}

void AuAtomRenderInfo::DeleteModelGLSL(AuGLModelInstance* pm)
{
	m_ModelCache.DeleteModel(pm);
}

AuGLModelInstance* AuAtomRenderInfo::LoadModelThreaded(const QString& fileName, bool bLightsOn, double scale)
{
	return m_ModelCache.LoadModelThreaded(fileName, bLightsOn, scale);
}

void AuAtomRenderInfo::PlaySound(unsigned int& audioSource, int& curSound, int sound, float posX, float posY, float posZ,
		float gain, float pitch, bool loopSound)
{
	if(!al)
		return;
	SOUND_EFFECT cur = (SOUND_EFFECT)curSound;
	al->Play(audioSource, cur, (SOUND_EFFECT)sound, posX, posY, posZ, gain, pitch, loopSound);
	curSound = cur;
}

// 'curSound' and 'sound' are SOUND_EFFECT values
void AuAtomRenderInfo::PlaySound(unsigned int& audioSource, int& curSound, int sound, float posX, float posY, float posZ,
		float gain, float pitch, bool loopSound, float referenceDistance, float rolloffFactor, float secOffset)
{
	if(!al)
		return;
	SOUND_EFFECT cur = (SOUND_EFFECT)curSound;
	al->Play(audioSource, cur, (SOUND_EFFECT)sound, posX, posY, posZ, gain, pitch, loopSound, referenceDistance, rolloffFactor,
			secOffset);
	curSound = cur;
}

void AuAtomRenderInfo::PlaySound(unsigned int& audioSource, unsigned int audioBuffer, float posX, float posY, float posZ,
		float gain, float pitch, float referenceDistance, float rolloffFactor)
{
	if(!al)
		return;
	al->Play(audioSource, audioBuffer, posX, posY, posZ, gain, pitch, referenceDistance, rolloffFactor);
}

void AuAtomRenderInfo::StopSound(unsigned int& audioSource)
{
	if(!al)
		return;
	al->StopSound(audioSource);
}

void AuAtomRenderInfo::DeleteSound(unsigned int audioBuffer)
{
	if(!al)
		return;
	al->DeleteSound(audioBuffer);
}

