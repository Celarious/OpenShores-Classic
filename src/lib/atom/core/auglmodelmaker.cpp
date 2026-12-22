//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: auglmodelmaker.cpp,v 1.162 2022/05/09 16:24:31 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "auglmodelmaker.h"
#include "aulegacyscmodel.h"
#include "ausceneskybox.h"
#include "augleffects.h"
//
#include "aubddesign.h"
#include "auscdesign.h"
#include "aufilever.h"
#include "auglobal.h"
#include "daatomlist.h"
#include "dabd.h"
#include "dalegacycity.h"
#include "dadesigner.h"
#include "dastar.h"
#include "daworldglobe.h"
#include "daworldringsection.h"
#include "dgdata.h"
#include "hashpack.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QThreadPool>
#include <cmath>
#include <cstring>
#include <unordered_map>

#define ATGLOBE_MODEL_VER				0x17					// WGA12345 globe model files in temporary cache
#define FLATGLOBE_MODEL_VER				0x17					// WGF12345 flat globe model files in temporary cache
#define NEARGLOBE_MODEL_VER				0x15					// WGN12345 globe model files in temporary cache

#define c_CacheDebugs					false					// True to log cache hits/misses.

bool AuRunnable::RunStart()
{
	// When the program is killed, the global data pointer gets set to null.
	if(!gp_AuGlobal || m_Killed)
	{
		RunFinish();
		return false;
	}
	m_RunState = 1;
	return true;
}

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuGLModelMaker::AuGLModelMaker(bool cacheEnabled)
{
	m_CacheEnabled = cacheEnabled;
	//qDebug() << "AuGLModelMaker::AuGLModelMaker cacheEnabled" << cacheEnabled;
}

AuGLModelMaker::~AuGLModelMaker()
{
	ClearLegacySc();
	// Deletion of these objects causes the thread pool to crash if they are still being processed.
	// It's better to just let the memory leak on the ones that are still running, to be cleaned up by the OS.
#if !defined(QT_NO_DEBUG)
	int animaliaDeleted = 0;
	int animaliaRunning = 0;
	int animaliaDeletedDel = 0;
	int animaliaRunningDel = 0;
#endif
	{
		unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator ami = m_Animalia.begin();
		while(ami != m_Animalia.end())
		{
			if((*ami).second->IsDoneRunning())
			{
				delete (*ami).second;
				ami = m_Animalia.erase(ami);
#if !defined(QT_NO_DEBUG)
				animaliaDeleted++;
#endif
			}
			else
			{
				ami++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
				animaliaRunning++;
#endif
			}
		}

		QList<AuAnimaliaModel*>::iterator adi = m_AnimaliaToDelete.begin();
		while(adi != m_AnimaliaToDelete.end())
		{
			if((*adi)->IsDoneRunning())
			{
				delete *adi;
				adi = m_AnimaliaToDelete.erase(adi);
#if !defined(QT_NO_DEBUG)
				animaliaDeletedDel++;
#endif
			}
			else
			{
				adi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
				animaliaRunningDel++;
#endif
			}
		}
	}

#if !defined(QT_NO_DEBUG)
	int bdDeleted = 0;
	int bdRunning = 0;
	int bdDeletedDel = 0;
	int bdRunningDel = 0;
#endif
	{
		unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator ami = m_Animalia.begin();
		while(ami != m_Animalia.end())
		{
			if((*ami).second->IsDoneRunning())
			{
				delete (*ami).second;
				ami = m_Animalia.erase(ami);
#if !defined(QT_NO_DEBUG)
				bdDeleted++;
#endif
			}
			else
			{
				ami++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
				bdRunning++;
#endif
			}
		}

		QList<AuAnimaliaModel*>::iterator adi = m_AnimaliaToDelete.begin();
		while(adi != m_AnimaliaToDelete.end())
		{
			if((*adi)->IsDoneRunning())
			{
				delete *adi;
				adi = m_AnimaliaToDelete.erase(adi);
#if !defined(QT_NO_DEBUG)
				bdDeletedDel++;
#endif
			}
			else
			{
				adi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
				bdRunningDel++;
#endif
			}
		}
	}

#if !defined(QT_NO_DEBUG)
	int flatGlobesDeleted = 0;
	int flatGlobesRunning = 0;
#endif
	unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::iterator gmi = m_FlatGlobes.begin();
	while(gmi != m_FlatGlobes.end())
	{
		if((*gmi).second->IsDoneRunning())
		{
			delete (*gmi).second;
			gmi = m_FlatGlobes.erase(gmi);
#if !defined(QT_NO_DEBUG)
			flatGlobesDeleted++;
#endif
		}
		else
		{
			gmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			flatGlobesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delFlatGlobesDeleted = 0;
	int delFlatGlobesRunning = 0;
#endif
	QList<AuFlatGlobeModel*>::iterator gdi = m_FlatGlobesToDelete.begin();
	while(gdi != m_FlatGlobesToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			delete *gdi;
			gdi = m_FlatGlobesToDelete.erase(gdi);
#if !defined(QT_NO_DEBUG)
			delFlatGlobesDeleted++;
#endif
		}
		else
		{
			gdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delFlatGlobesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int globesDeleted = 0;
	int globesRunning = 0;
#endif
	unordered_map<AuId, AuGlobeModel*, AuIdHash>::iterator fgmi = m_Globes.begin();
	while(fgmi != m_Globes.end())
	{
		if((*fgmi).second->IsDoneRunning())
		{
			delete (*fgmi).second;
			fgmi = m_Globes.erase(fgmi);
#if !defined(QT_NO_DEBUG)
			globesDeleted++;
#endif
		}
		else
		{
			fgmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			globesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delGlobesDeleted = 0;
	int delGlobesRunning = 0;
#endif
	QList<AuGlobeModel*>::iterator fgdi = m_GlobesToDelete.begin();
	while(fgdi != m_GlobesToDelete.end())
	{
		if((*fgdi)->IsDoneRunning())
		{
			delete *fgdi;
			fgdi = m_GlobesToDelete.erase(fgdi);
#if !defined(QT_NO_DEBUG)
			delGlobesDeleted++;
#endif
		}
		else
		{
			fgdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delGlobesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int globeTrisDeleted = 0;
	int globeTrisRunning = 0;
#endif
	unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gtmi = m_GlobeTris.begin();
	while(gtmi != m_GlobeTris.end())
	{
		if((*gtmi).second->IsDoneRunning())
		{
			delete (*gtmi).second;
			gtmi = m_GlobeTris.erase(gtmi);
#if !defined(QT_NO_DEBUG)
			globeTrisDeleted++;
#endif
		}
		else
		{
			gtmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			globeTrisRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delGlobeTrisDeleted = 0;
	int delGlobeTrisRunning = 0;
#endif
	QList<AuGlobeModelTri*>::iterator gtdi = m_GlobeTrisToDelete.begin();
	while(gtdi != m_GlobeTrisToDelete.end())
	{
		if((*gtdi)->IsDoneRunning())
		{
			delete *gtdi;
			gtdi = m_GlobeTrisToDelete.erase(gtdi);
#if !defined(QT_NO_DEBUG)
			delGlobeTrisDeleted++;
#endif
		}
		else
		{
			gtdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delGlobeTrisRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int nearGlobesDeleted = 0;
	int nearGlobesRunning = 0;
#endif
	unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::iterator ngmi = m_NearGlobes.begin();
	while(ngmi != m_NearGlobes.end())
	{
		if((*ngmi).second->IsDoneRunning())
		{
			delete (*ngmi).second;
			ngmi = m_NearGlobes.erase(ngmi);
#if !defined(QT_NO_DEBUG)
			nearGlobesDeleted++;
#endif
		}
		else
		{
			ngmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			nearGlobesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delNearGlobesDeleted = 0;
	int delNearGlobesRunning = 0;
#endif
	QList<AuNearGlobeModel*>::iterator ngdi = m_NearGlobesToDelete.begin();
	while(ngdi != m_NearGlobesToDelete.end())
	{
		if((*ngdi)->IsDoneRunning())
		{
			delete *ngdi;
			ngdi = m_NearGlobesToDelete.erase(ngdi);
#if !defined(QT_NO_DEBUG)
			delNearGlobesDeleted++;
#endif
		}
		else
		{
			ngdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delNearGlobesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int flatRingworldSectionsDeleted = 0;
	int flatRingworldSectionsRunning = 0;
#endif
	unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::iterator frsmi = m_FlatRingworldSections.begin();
	while(frsmi != m_FlatRingworldSections.end())
	{
		if((*frsmi).second->IsDoneRunning())
		{
			delete (*frsmi).second;
			frsmi = m_FlatRingworldSections.erase(frsmi);
#if !defined(QT_NO_DEBUG)
			flatRingworldSectionsDeleted++;
#endif
		}
		else
		{
			frsmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			flatRingworldSectionsRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delFlatRingworldSectionsDeleted = 0;
	int delFlatRingworldSectionsRunning = 0;
#endif
	QList<AuFlatGlobeModel*>::iterator frsdi = m_FlatRingworldSectionsToDelete.begin();
	while(frsdi != m_FlatRingworldSectionsToDelete.end())
	{
		if((*frsdi)->IsDoneRunning())
		{
			delete *frsdi;
			frsdi = m_FlatRingworldSectionsToDelete.erase(frsdi);
#if !defined(QT_NO_DEBUG)
			delFlatRingworldSectionsDeleted++;
#endif
		}
		else
		{
			frsdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delFlatRingworldSectionsRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int ringworldSectionsDeleted = 0;
	int ringworldSectionsRunning = 0;
#endif
	unordered_map<AuId, AuGlobeModel*, AuIdHash>::iterator rsmi = m_RingworldSections.begin();
	while(rsmi != m_RingworldSections.end())
	{
		if((*rsmi).second->IsDoneRunning())
		{
			delete (*rsmi).second;
			rsmi = m_RingworldSections.erase(rsmi);
#if !defined(QT_NO_DEBUG)
			ringworldSectionsDeleted++;
#endif
		}
		else
		{
			rsmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			ringworldSectionsRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delRingworldSectionsDeleted = 0;
	int delRingworldSectionsRunning = 0;
#endif
	QList<AuGlobeModel*>::iterator rsdi = m_RingworldSectionsToDelete.begin();
	while(rsdi != m_RingworldSectionsToDelete.end())
	{
		if((*rsdi)->IsDoneRunning())
		{
			delete *rsdi;
			rsdi = m_RingworldSectionsToDelete.erase(rsdi);
#if !defined(QT_NO_DEBUG)
			delRingworldSectionsDeleted++;
#endif
		}
		else
		{
			rsdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delRingworldSectionsRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int ringworldSectionTrisDeleted = 0;
	int ringworldSectionTrisRunning = 0;
#endif
	unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator rstmi = m_RingworldSectionTris.begin();
	while(rstmi != m_RingworldSectionTris.end())
	{
		if((*rstmi).second->IsDoneRunning())
		{
			delete (*rstmi).second;
			rstmi = m_RingworldSectionTris.erase(rstmi);
#if !defined(QT_NO_DEBUG)
			ringworldSectionTrisDeleted++;
#endif
		}
		else
		{
			rstmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			ringworldSectionTrisRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delRingworldSectionTrisDeleted = 0;
	int delRingworldSectionTrisRunning = 0;
#endif
	QList<AuGlobeModelTri*>::iterator rstdi = m_RingworldSectionTrisToDelete.begin();
	while(rstdi != m_RingworldSectionTrisToDelete.end())
	{
		if((*rstdi)->IsDoneRunning())
		{
			delete *rstdi;
			rstdi = m_RingworldSectionTrisToDelete.erase(rstdi);
#if !defined(QT_NO_DEBUG)
			delRingworldSectionTrisDeleted++;
#endif
		}
		else
		{
			rstdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delRingworldSectionTrisRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int nearRingworldSectionsDeleted = 0;
	int nearRingworldSectionsRunning = 0;
#endif
	unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::iterator nrsmi = m_NearRingworldSections.begin();
	while(nrsmi != m_NearRingworldSections.end())
	{
		if((*nrsmi).second->IsDoneRunning())
		{
			delete (*nrsmi).second;
			nrsmi = m_NearRingworldSections.erase(nrsmi);
#if !defined(QT_NO_DEBUG)
			nearRingworldSectionsDeleted++;
#endif
		}
		else
		{
			nrsmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			nearRingworldSectionsRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delNearRingworldSectionsDeleted = 0;
	int delNearRingworldSectionsRunning = 0;
#endif
	QList<AuNearGlobeModel*>::iterator nrsdi = m_NearRingworldSectionsToDelete.begin();
	while(nrsdi != m_NearRingworldSectionsToDelete.end())
	{
		if((*nrsdi)->IsDoneRunning())
		{
			delete *nrsdi;
			nrsdi = m_NearRingworldSectionsToDelete.erase(nrsdi);
#if !defined(QT_NO_DEBUG)
			delNearRingworldSectionsDeleted++;
#endif
		}
		else
		{
			nrsdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delNearRingworldSectionsRunning++;
#endif
		}
	}

	// Flora Images
#if !defined(QT_NO_DEBUG)
	int floraImagesDeleted = 0;
	int floraImagesRunning = 0;
#endif
	unordered_map<AuId, AuFloraImage*, AuIdHash>::iterator fii = m_FloraImages.begin();
	while(fii != m_FloraImages.end())
	{
		if((*fii).second->IsDoneRunning())
		{
			delete (*fii).second;
			fii = m_FloraImages.erase(fii);
#if !defined(QT_NO_DEBUG)
			floraImagesDeleted++;
#endif
		}
		else
		{
			fii++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			floraImagesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delFloraImagesDeleted = 0;
	int delFloraImagesRunning = 0;
#endif
	QList<AuFloraImage*>::iterator fidi = m_FloraImagesToDelete.begin();
	while(fidi != m_FloraImagesToDelete.end())
	{
		if((*fidi)->IsDoneRunning())
		{
			delete *fidi;
			fidi = m_FloraImagesToDelete.erase(fidi);
#if !defined(QT_NO_DEBUG)
			delFloraImagesDeleted++;
#endif
		}
		else
		{
			fidi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delFloraImagesRunning++;
#endif
		}
	}

	// Flora
#if !defined(QT_NO_DEBUG)
	int floraModelsDeleted = 0;
	int floraModelsRunning = 0;
#endif
	unordered_map<AuId, AuFloraModel*, AuIdHash>::iterator fmi = m_Flora.begin();
	while(fmi != m_Flora.end())
	{
		if((*fmi).second->IsDoneRunning())
		{
			delete (*fmi).second;
			fmi = m_Flora.erase(fmi);
#if !defined(QT_NO_DEBUG)
			floraModelsDeleted++;
#endif
		}
		else
		{
			fmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			floraModelsRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delFloraModelsDeleted = 0;
	int delFloraModelsRunning = 0;
#endif
	QList<AuFloraModel*>::iterator fdi = m_FloraToDelete.begin();
	while(fdi != m_FloraToDelete.end())
	{
		if((*fdi)->IsDoneRunning())
		{
			delete *fdi;
			fdi = m_FloraToDelete.erase(fdi);
#if !defined(QT_NO_DEBUG)
			delFloraModelsDeleted++;
#endif
		}
		else
		{
			fdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delFloraModelsRunning++;
#endif
		}
	}

	// Grass Images
#if !defined(QT_NO_DEBUG)
	int grassImagesDeleted = 0;
	int grassImagesRunning = 0;
#endif
	unordered_multimap<AuId, AuGrassImages*, AuIdHash>::iterator gii = m_GrassImages.begin();
	while(gii != m_GrassImages.end())
	{
		if((*gii).second->IsDoneRunning())
		{
			delete (*gii).second;
			gii = m_GrassImages.erase(gii);
#if !defined(QT_NO_DEBUG)
			grassImagesDeleted++;
#endif
		}
		else
		{
			gii++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			grassImagesRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delGrassImagesDeleted = 0;
	int delGrassImagesRunning = 0;
#endif
	QList<AuGrassImages*>::iterator gidi = m_GrassImagesToDelete.begin();
	while(gidi != m_GrassImagesToDelete.end())
	{
		if((*gidi)->IsDoneRunning())
		{
			delete *gidi;
			gidi = m_GrassImagesToDelete.erase(gidi);
#if !defined(QT_NO_DEBUG)
			delGrassImagesDeleted++;
#endif
		}
		else
		{
			gidi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delGrassImagesRunning++;
#endif
		}
	}

	// Rocks
#if !defined(QT_NO_DEBUG)
	int rocksDeleted = 0;
	int rocksRunning = 0;
#endif
	unordered_map<AuId, AuRockModel*, AuIdHash>::iterator rmi = m_Rock.begin();
	while(rmi != m_Rock.end())
	{
		if((*rmi).second->IsDoneRunning())
		{
			delete (*rmi).second;
			rmi = m_Rock.erase(rmi);
#if !defined(QT_NO_DEBUG)
			rocksDeleted++;
#endif
		}
		else
		{
			rmi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			rocksRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delRocksDeleted = 0;
	int delRocksRunning = 0;
#endif
	QList<AuRockModel*>::iterator rdi = m_RockToDelete.begin();
	while(rdi != m_RockToDelete.end())
	{
		if((*rdi)->IsDoneRunning())
		{
			delete *rdi;
			rdi = m_RockToDelete.erase(rdi);
#if !defined(QT_NO_DEBUG)
			delRocksDeleted++;
#endif
		}
		else
		{
			rdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delRocksRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int wxDeleted = 0;
	int wxRunning = 0;
#endif
	unordered_map<AuId, AuWeatherData*, AuIdHash>::iterator wi = m_Wx.begin();
	while(wi != m_Wx.end())
	{
		if((*wi).second->IsDoneRunning())
		{
			delete (*wi).second;
			wi = m_Wx.erase(wi);
#if !defined(QT_NO_DEBUG)
			wxDeleted++;
#endif
		}
		else
		{
			wi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			wxRunning++;
#endif
		}
	}

#if !defined(QT_NO_DEBUG)
	int delWxDeleted = 0;
	int delWxRunning = 0;
#endif
	QList<AuWeatherData*>::iterator wdi = m_WxToDelete.begin();
	while(wdi != m_WxToDelete.end())
	{
		if((*wdi)->IsDoneRunning())
		{
			delete *wdi;
			wdi = m_WxToDelete.erase(wdi);
#if !defined(QT_NO_DEBUG)
			delWxDeleted++;
#endif
		}
		else
		{
			wdi++;	// Let this one leak. Don't kill it while it's still running.
#if !defined(QT_NO_DEBUG)
			delWxRunning++;
#endif
		}
	}

	/*
#if !defined(QT_NO_DEBUG)
	qDebug() << "AuGLModelMaker cleanup";
	if(animaliaDeleted)
		qDebug() << animaliaDeleted << "animalia deleted";
	if(animaliaRunning)
		qDebug() << animaliaRunning << "animalia running...leaked";
	if(animaliaDeletedDel)
		qDebug() << animaliaDeletedDel << "deleted animalia deleted";
	if(animaliaRunningDel)
		qDebug() << animaliaRunningDel << "deleted animalia running...leaked";
	if(bdDeleted)
		qDebug() << bdDeleted << "bd deleted";
	if(bdRunning)
		qDebug() << bdRunning << "bd running...leaked";
	if(bdDeletedDel)
		qDebug() << bdDeletedDel << "deleted bd deleted";
	if(bdRunningDel)
		qDebug() << bdRunningDel << "deleted bd running...leaked";

	if(flatGlobesDeleted)
		qDebug() << flatGlobesDeleted << "flat globes deleted";
	if(flatGlobesRunning)
		qDebug() << flatGlobesRunning << "flat globes running...leaked";
	if(delFlatGlobesDeleted)
		qDebug() << delFlatGlobesDeleted << "deleted flat globes deleted";
	if(delFlatGlobesRunning)
		qDebug() << delFlatGlobesRunning << "deleted flat globes running...leaked";
	if(globesDeleted)
		qDebug() << globesDeleted << "globes deleted";
	if(globesRunning)
		qDebug() << globesRunning << "globes running...leaked";
	if(delGlobesDeleted)
		qDebug() << delGlobesDeleted << "deleted globes deleted";
	if(delGlobesRunning)
		qDebug() << delGlobesRunning << "deleted globes running...leaked";
	if(globeTrisDeleted)
		qDebug() << globeTrisDeleted << "globe tris deleted";
	if(globeTrisRunning)
		qDebug() << globeTrisRunning << "globe tris running...leaked";
	if(delGlobeTrisDeleted)
		qDebug() << delGlobeTrisDeleted << "deleted globe tris deleted";
	if(delGlobeTrisRunning)
		qDebug() << delGlobeTrisRunning << "deleted globe tris running...leaked";
	if(nearGlobesDeleted)
		qDebug() << nearGlobesDeleted << "near globes deleted";
	if(nearGlobesRunning)
		qDebug() << nearGlobesRunning << "near globes running...leaked";
	if(delNearGlobesDeleted)
		qDebug() << delNearGlobesDeleted << "deleted near globes deleted";
	if(delNearGlobesRunning)
		qDebug() << delNearGlobesRunning << "deleted near globes running...leaked";
	if(flatRingworldSectionsDeleted)
		qDebug() << flatRingworldSectionsDeleted << "flat ringworld sections deleted";
	if(flatRingworldSectionsRunning)
		qDebug() << flatRingworldSectionsRunning << "flat ringworld sections running...leaked";
	if(delFlatRingworldSectionsDeleted)
		qDebug() << delFlatRingworldSectionsDeleted << "deleted flat ringworld sections deleted";
	if(delFlatRingworldSectionsRunning)
		qDebug() << delFlatRingworldSectionsRunning << "deleted flat ringworld sections running...leaked";
	if(ringworldSectionsDeleted)
		qDebug() << ringworldSectionsDeleted << "ringworld sections deleted";
	if(ringworldSectionsRunning)
		qDebug() << ringworldSectionsRunning << "ringworld sections running...leaked";
	if(delRingworldSectionsDeleted)
		qDebug() << delRingworldSectionsDeleted << "deleted ringworld sections deleted";
	if(delRingworldSectionsRunning)
		qDebug() << delRingworldSectionsRunning << "deleted ringworld sections running...leaked";
	if(ringworldSectionTrisDeleted)
		qDebug() << ringworldSectionTrisDeleted << "ringworld section tris deleted";
	if(ringworldSectionTrisRunning)
		qDebug() << ringworldSectionTrisRunning << "ringworld section tris running...leaked";
	if(delRingworldSectionTrisDeleted)
		qDebug() << delRingworldSectionTrisDeleted << "deleted ringworld section tris deleted";
	if(delRingworldSectionTrisRunning)
		qDebug() << delRingworldSectionTrisRunning << "deleted ringworld section tris running...leaked";
	if(nearRingworldSectionsDeleted)
		qDebug() << nearRingworldSectionsDeleted << "near ringworld sections deleted";
	if(nearRingworldSectionsRunning)
		qDebug() << nearRingworldSectionsRunning << "near ringworld sections running...leaked";
	if(delNearRingworldSectionsDeleted)
		qDebug() << delNearRingworldSectionsDeleted << "deleted near ringworld sections deleted";
	if(delNearRingworldSectionsRunning)
		qDebug() << delNearRingworldSectionsRunning << "deleted near ringworld sections running...leaked";
	if(floraImagesDeleted)
		qDebug() << floraImagesDeleted << "flora images deleted";
	if(floraImagesRunning)
		qDebug() << floraImagesRunning << "flora images running...leaked";
	if(delFloraImagesDeleted)
		qDebug() << delFloraImagesDeleted << "deleted flora images deleted";
	if(delFloraImagesRunning)
		qDebug() << delFloraImagesRunning << "deleted flora images running...leaked";
	if(floraModelsDeleted)
		qDebug() << floraModelsDeleted << "flora models deleted";
	if(floraModelsRunning)
		qDebug() << floraModelsRunning << "flora models running...leaked";
	if(delFloraModelsDeleted)
		qDebug() << delFloraModelsDeleted << "deleted flora models deleted";
	if(delFloraModelsRunning)
		qDebug() << delFloraModelsRunning << "deleted flora models running...leaked";

	if(grassImagesDeleted)
		qDebug() << grassImagesDeleted << "grass images deleted";
	if(grassImagesRunning)
		qDebug() << grassImagesRunning << "grass images running...leaked";
	if(delGrassImagesDeleted)
		qDebug() << delGrassImagesDeleted << "deleted grass images deleted";
	if(delGrassImagesRunning)
		qDebug() << delGrassImagesRunning << "deleted grass images running...leaked";

	if(rocksDeleted)
		qDebug() << rocksDeleted << "rocks deleted";
	if(rocksRunning)
		qDebug() << rocksRunning << "rocks running...leaked";
	if(delRocksDeleted)
		qDebug() << delRocksDeleted << "deleted rocks deleted";
	if(delRocksRunning)
		qDebug() << delRocksRunning << "deleted rocks running...leaked";

	if(wxDeleted)
		qDebug() << wxDeleted << "weather data deleted";
	if(wxRunning)
		qDebug() << wxRunning << "weather data running...leaked";
	if(delWxDeleted)
		qDebug() << delWxDeleted << "deleted weather data deleted";
	if(delWxRunning)
		qDebug() << delWxRunning << "deleted weather data running...leaked";
#endif
	*/
}

bool AuGLModelMaker::IsBusy() const
{
	for(const auto& entry : m_LegacyScModels)
	{
		const auto model = entry.toStrongRef();
		if(model && model->IsBusy()) return true;
	}
	{
		for(unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::const_iterator tmi = m_Animalia.begin(); tmi != m_Animalia.end();
				tmi++)
			if(!(*tmi).second->IsDoneRunning())
				return true;										// Found a busy runnable.

		for(QList<AuAnimaliaModel*>::const_iterator tdi = m_AnimaliaToDelete.cbegin(); tdi != m_AnimaliaToDelete.cend(); tdi++)
			if(!(*tdi)->IsDoneRunning())
				return true;										// Found a busy runnable.
	}

	{
		for(unordered_multimap<quint32, AuBdModel*, AuDesignIdHash>::const_iterator tmi = m_Bd.begin(); tmi != m_Bd.end(); tmi++)
			if(!(*tmi).second->IsDoneRunning())
				return true;										// Found a busy runnable.

		for(QList<AuBdModel*>::const_iterator tdi = m_BdToDelete.cbegin(); tdi != m_BdToDelete.cend(); tdi++)
			if(!(*tdi)->IsDoneRunning())
				return true;										// Found a busy runnable.
	}

	{
		for(unordered_multimap<quint32, AuBdFrame*, AuDesignIdHash>::const_iterator tmi = m_BdFrame.begin(); tmi != m_BdFrame.end();
				tmi++)
			if(!(*tmi).second->IsDoneRunning())
				return true;										// Found a busy runnable.

		for(QList<AuBdFrame*>::const_iterator tdi = m_BdFrameToDelete.cbegin(); tdi != m_BdFrameToDelete.cend(); tdi++)
			if(!(*tdi)->IsDoneRunning())
				return true;										// Found a busy runnable.
	}

	for(unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::const_iterator tmi = m_FlatGlobes.begin(); tmi != m_FlatGlobes.end();
			tmi++)
		if(!(*tmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuFlatGlobeModel*>::const_iterator tdi = m_FlatGlobesToDelete.cbegin(); tdi != m_FlatGlobesToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(unordered_map<AuId, AuGlobeModel*, AuIdHash>::const_iterator tmi = m_Globes.begin(); tmi != m_Globes.end(); tmi++)
		if(!(*tmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuGlobeModel*>::const_iterator tdi = m_GlobesToDelete.cbegin(); tdi != m_GlobesToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::const_iterator gtmi = m_GlobeTris.begin(); gtmi != m_GlobeTris.end();
			gtmi++)
		if(!(*gtmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuGlobeModelTri*>::const_iterator gtdi = m_GlobeTrisToDelete.cbegin(); gtdi != m_GlobeTrisToDelete.cend();
			gtdi++)
		if(!(*gtdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::const_iterator tmi = m_NearGlobes.begin(); tmi != m_NearGlobes.end();
			tmi++)
		if(!(*tmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuNearGlobeModel*>::const_iterator tdi = m_NearGlobesToDelete.cbegin(); tdi != m_NearGlobesToDelete.cend();
			tdi++)
		if(!(*tdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(unordered_map<AuId, AuGlobeModel*, AuIdHash>::const_iterator tmi = m_RingworldSections.begin();
			tmi != m_RingworldSections.end(); tmi++)
		if(!(*tmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuGlobeModel*>::const_iterator tdi = m_RingworldSectionsToDelete.cbegin();
			tdi != m_RingworldSectionsToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::const_iterator gtmi = m_RingworldSectionTris.begin();
			gtmi != m_RingworldSectionTris.end(); gtmi++)
		if(!(*gtmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuGlobeModelTri*>::const_iterator gtdi = m_RingworldSectionTrisToDelete.cbegin();
			gtdi != m_RingworldSectionTrisToDelete.cend(); gtdi++)
		if(!(*gtdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::const_iterator tmi = m_NearRingworldSections.begin();
			tmi != m_NearRingworldSections.end(); tmi++)
		if(!(*tmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuNearGlobeModel*>::const_iterator tdi = m_NearRingworldSectionsToDelete.cbegin();
			tdi != m_NearRingworldSectionsToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	// Flora Images
	for(unordered_map<AuId, AuFloraImage*, AuIdHash>::const_iterator fii = m_FloraImages.begin(); fii != m_FloraImages.end(); fii++)
		if(!(*fii).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuFloraImage*>::const_iterator fidi = m_FloraImagesToDelete.cbegin(); fidi != m_FloraImagesToDelete.cend();
			fidi++)
		if(!(*fidi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	// Flora
	for(unordered_map<AuId, AuFloraModel*, AuIdHash>::const_iterator fmi = m_Flora.begin(); fmi != m_Flora.end(); fmi++)
		if(!(*fmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuFloraModel*>::const_iterator fdi = m_FloraToDelete.cbegin(); fdi != m_FloraToDelete.cend(); fdi++)
		if(!(*fdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	// Grass Images
	for(unordered_multimap<AuId, AuGrassImages*, AuIdHash>::const_iterator gii = m_GrassImages.begin(); gii != m_GrassImages.end();
			gii++)
		if(!(*gii).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuGrassImages*>::const_iterator gidi = m_GrassImagesToDelete.cbegin(); gidi != m_GrassImagesToDelete.cend();
			gidi++)
		if(!(*gidi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	// Rock
	for(unordered_map<AuId, AuRockModel*, AuIdHash>::const_iterator rmi = m_Rock.begin(); rmi != m_Rock.end(); rmi++)
		if(!(*rmi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuRockModel*>::const_iterator rdi = m_RockToDelete.cbegin(); rdi != m_RockToDelete.cend(); rdi++)
		if(!(*rdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	// Weather
	for(unordered_map<AuId, AuWeatherData*, AuIdHash>::const_iterator wi = m_Wx.begin(); wi != m_Wx.end(); wi++)
		if(!(*wi).second->IsDoneRunning())
			return true;										// Found a busy runnable.

	for(QList<AuWeatherData*>::const_iterator wdi = m_WxToDelete.cbegin(); wdi != m_WxToDelete.cend(); wdi++)
		if(!(*wdi)->IsDoneRunning())
			return true;										// Found a busy runnable.

	// We get here if there are no runnables that are still running.
	return false;
}

int AuGLModelMaker::BusyThreadCount() const
{
	int busyThreads = 0;
	for(const auto& entry : m_LegacyScModels)
	{
		const auto model = entry.toStrongRef();
		if(model && model->IsBusy()) ++busyThreads;
	}

	for(unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::const_iterator tmi = m_Animalia.cbegin(); tmi != m_Animalia.cend();
			tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuAnimaliaModel*>::const_iterator tdi = m_AnimaliaToDelete.cbegin(); tdi != m_AnimaliaToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_multimap<quint32, AuBdModel*, AuDesignIdHash>::const_iterator tmi = m_Bd.cbegin(); tmi != m_Bd.cend(); tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuBdModel*>::const_iterator tdi = m_BdToDelete.cbegin(); tdi != m_BdToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_multimap<quint32, AuBdFrame*, AuDesignIdHash>::const_iterator tmi = m_BdFrame.cbegin(); tmi != m_BdFrame.cend();
			tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuBdFrame*>::const_iterator tdi = m_BdFrameToDelete.cbegin(); tdi != m_BdFrameToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::const_iterator tmi = m_FlatGlobes.begin(); tmi != m_FlatGlobes.end();
			tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuFlatGlobeModel*>::const_iterator tdi = m_FlatGlobesToDelete.cbegin(); tdi != m_FlatGlobesToDelete.cend();
			tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_map<AuId, AuGlobeModel*, AuIdHash>::const_iterator tmi = m_Globes.begin(); tmi != m_Globes.end(); tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuGlobeModel*>::const_iterator tdi = m_GlobesToDelete.cbegin(); tdi != m_GlobesToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::const_iterator gtmi = m_GlobeTris.begin(); gtmi != m_GlobeTris.end(); gtmi++)
		if(!(*gtmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuGlobeModelTri*>::const_iterator gtdi = m_GlobeTrisToDelete.cbegin(); gtdi != m_GlobeTrisToDelete.cend();
			gtdi++)
		if(!(*gtdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::const_iterator tmi = m_NearGlobes.begin(); tmi != m_NearGlobes.end(); tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuNearGlobeModel*>::const_iterator tdi = m_NearGlobesToDelete.cbegin(); tdi != m_NearGlobesToDelete.cend();
			tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_map<AuId, AuGlobeModel*, AuIdHash>::const_iterator tmi = m_RingworldSections.begin(); tmi != m_RingworldSections.end();
			tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuGlobeModel*>::const_iterator tdi = m_RingworldSectionsToDelete.cbegin();
			tdi != m_RingworldSectionsToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::const_iterator gtmi = m_RingworldSectionTris.begin();
			gtmi != m_RingworldSectionTris.end(); gtmi++)
		if(!(*gtmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuGlobeModelTri*>::const_iterator gtdi = m_RingworldSectionTrisToDelete.cbegin();
			gtdi != m_RingworldSectionTrisToDelete.cend(); gtdi++)
		if(!(*gtdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::const_iterator tmi = m_NearRingworldSections.begin();
			tmi != m_NearRingworldSections.end(); tmi++)
		if(!(*tmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuNearGlobeModel*>::const_iterator tdi = m_NearRingworldSectionsToDelete.cbegin();
			tdi != m_NearRingworldSectionsToDelete.cend(); tdi++)
		if(!(*tdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	// Flora Images
	for(unordered_map<AuId, AuFloraImage*, AuIdHash>::const_iterator fii = m_FloraImages.begin(); fii != m_FloraImages.end(); fii++)
		if(!(*fii).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuFloraImage*>::const_iterator fidi = m_FloraImagesToDelete.cbegin(); fidi != m_FloraImagesToDelete.cend();
			fidi++)
		if(!(*fidi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	// Flora
	for(unordered_map<AuId, AuFloraModel*, AuIdHash>::const_iterator fmi = m_Flora.begin(); fmi != m_Flora.end(); fmi++)
		if(!(*fmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuFloraModel*>::const_iterator fdi = m_FloraToDelete.cbegin(); fdi != m_FloraToDelete.cend(); fdi++)
		if(!(*fdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	// Grass Images
	for(unordered_multimap<AuId, AuGrassImages*, AuIdHash>::const_iterator gii = m_GrassImages.begin(); gii != m_GrassImages.end(); gii++)
		if(!(*gii).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuGrassImages*>::const_iterator gidi = m_GrassImagesToDelete.cbegin(); gidi != m_GrassImagesToDelete.cend();
			gidi++)
		if(!(*gidi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	// Rock
	for(unordered_map<AuId, AuRockModel*, AuIdHash>::const_iterator rmi = m_Rock.begin(); rmi != m_Rock.end(); rmi++)
		if(!(*rmi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuRockModel*>::const_iterator rdi = m_RockToDelete.cbegin(); rdi != m_RockToDelete.cend(); rdi++)
		if(!(*rdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	// Weather
	for(unordered_map<AuId, AuWeatherData*, AuIdHash>::const_iterator wi = m_Wx.begin(); wi != m_Wx.end(); wi++)
		if(!(*wi).second->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	for(QList<AuWeatherData*>::const_iterator wdi = m_WxToDelete.cbegin(); wdi != m_WxToDelete.cend(); wdi++)
		if(!(*wdi)->IsDoneRunning())
			busyThreads++;										// Found a busy runnable.

	// Return count of runnables that are still running.
	return busyThreads;
}

bool AuGLModelMaker::Weather(AuWeather& wx, const DaWorldLL* world)
{
	//qDebug() << "AuGLModelMaker::Weather" << world->Id() << world->Name();
	unordered_map<AuId, AuWeatherData*, AuIdHash>::iterator wi = m_Wx.find(world->Id());
	if(wi != m_Wx.end())
		return (*wi).second->Weather(wx);						// Create the weather data when ready; returns true when done.
	else
	{
		// Insert a nu entry and give it to the thread pool to do the work.
		wi = m_Wx.insert(pair<AuId, AuWeatherData*>(world->Id(), new AuWeatherData(world->Id(), wx))).first;
		QThreadPool::globalInstance()->start((*wi).second, 0);			// Lower priority than terrain so terrain gets made first.
	}
	return false;
}

bool AuGLModelMaker::GrassTexture(QImage& grass, const DePlanetFlora* flora, int resourceZones, const AuId& planetId,
		quint32 genSeed, const AuTime& floraChange)
{
	const auto gi = m_GrassImages.find(planetId);
	if(gi != m_GrassImages.end())
	{
		if(gi->second->GrassImage(grass)) return true;
	}
	else
	{
		// This tile is a terrain material, also needed by distant/preview worlds
		// that never render local buildings or enter the decoration stage.
		AuGrassImages* images = new AuGrassImages(flora, resourceZones, genSeed, floraChange);
		m_GrassImages.insert(pair<AuId, AuGrassImages*>(planetId, images));
		QThreadPool::globalInstance()->start(images, -1);
	}
	DeferLegacySceneWork();
	return false;
}

void AuGLModelMaker::FloraTexture(AuGLEffects& re, DePlanetFlora& flora, const AuId& planetId, quint32 genSeed,
	int resourceZone, const AuTime& floraChange)
{
	if(!g_Au.IsLegacyGeneration())
	{
		flora.CreateDeviceObjects(re, planetId, genSeed, resourceZone, floraChange);
		return;
	}
	QImage image;
	bool found = false;
	const auto range = m_FloraImages.equal_range(planetId);
	for(auto gi = range.first; gi != range.second; ++gi)
		if(gi->second->ResourceZone() == resourceZone)
		{
			if(gi->second->IsDoneRunning() && !LegacyDecorationStep()) return;
			gi->second->FloraImage(flora, image);
			found = true;
			break;
		}
	if(!found && LegacyDecorationsReady(planetId))
	{
		AuFloraImage* job = new AuFloraImage(flora, genSeed, resourceZone, floraChange);
		m_FloraImages.insert(pair<AuId, AuFloraImage*>(planetId, job));
		QThreadPool::globalInstance()->start(job, -1);
	}
	if(image.isNull()) { DeferLegacySceneWork(); return; }
	if(!LegacyDecorationStep()) return;
	flora.CreateDeviceObjects(re, planetId, genSeed, resourceZone, floraChange, &image);
	if(flora.Texture()) DeleteFloraImage(planetId, resourceZone);
}

bool AuGLModelMaker::CreateFlora(const DaWorldLL* world, AuPoint& groundLoc, QMap<AuResKey, AuGlobeFlora>& grass,
		QMap<AuResKey, AuGlobeFlora>& shrubs, QMap<AuResKey, AuGlobeTree>& trees,
		QMap<AuResKey, AuGlobeFlora>& aquaticgrass, QMap<AuResKey, AuGlobeFlora>& aquaticshrubs)
{
	unordered_map<AuId, AuFloraModel*, AuIdHash>::iterator fmi = m_Flora.find(world->Id());
	if(fmi != m_Flora.end())
	{
		// Returns true when the result is valid, even if it's empty.
		if((*fmi).second->Flora(grass, shrubs, trees, aquaticgrass, aquaticshrubs))
		{
			groundLoc = (*fmi).second->GroundLoc();
			return true;
		}
	}
	else
	{
		// Insert a nu entry and give it to the thread pool to create the model.
		if(!LegacyDecorationsReady(world->Id())) return false;
		fmi = m_Flora.insert(pair<AuId, AuFloraModel*>(world->Id(), new AuFloraModel(world->Id(), groundLoc))).first;
		QThreadPool::globalInstance()->start((*fmi).second, g_Au.IsLegacyGeneration() ? -1 : 1);
	}
	DeferLegacySceneWork();
	return false;
}

bool AuGLModelMaker::CreateRocks(const DaWorldLL* world, AuPoint& groundLoc, QMap<AuResKey, AuGlobeRock>& rocks)
{
	unordered_map<AuId, AuRockModel*, AuIdHash>::iterator rmi = m_Rock.find(world->Id());
	// Generation includes a 100m margin. Replace completed work that no longer covers the viewer.
	if(rmi != m_Rock.end() && (*rmi).second->IsDoneRunning() &&
			(*rmi).second->GroundLoc().Distance2(groundLoc) > 100*FeetPerMeter()*100*FeetPerMeter())
	{
		DeleteRockModel(world->Id());
		rmi = m_Rock.end();
	}
	if(rmi != m_Rock.end())
	{
		if((*rmi).second->Rock(rocks))								// Returns true when the result is valid, even if it's empty.
		{
			groundLoc = (*rmi).second->GroundLoc();
			return true;
		}
	}
	else
	{
		// Insert a nu entry and give it to the thread pool to create the model.
		if(!LegacyDecorationsReady(world->Id())) return false;
		rmi = m_Rock.insert(pair<AuId, AuRockModel*>(world->Id(), new AuRockModel(world->Id(), groundLoc))).first;
		QThreadPool::globalInstance()->start((*rmi).second, g_Au.IsLegacyGeneration() ? -1 : 1);
	}
	DeferLegacySceneWork();
	return false;
}

// Determine the VAO id of the globe atom.
AuGLVAO AuGLModelMaker::NearGlobeModel(AuOpenGLFunctions& GLf, const DaWorldSphere* world)
{
	// Search hash for the specific globe model.
	unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::iterator gi = m_NearGlobes.find(world->Id());
	if(gi != m_NearGlobes.end())
		return (*gi).second->VAO(GLf);									// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuNearGlobeModel* gm = new AuNearGlobeModel(world->Id(), world->ModifyTime(), CacheEnabled());
		m_NearGlobes.insert(pair<AuId, AuNearGlobeModel*>(world->Id(), gm));
		QThreadPool::globalInstance()->start(gm, 1);			// Higher priority than ships so globe gets made first.
		return AuGLVAO();
	}
}

void AuGLModelMaker::Animalia(AuOpenGLFunctions& GLf, const AuId& id, AuAnimalia& animalia)
{
	QMultiMap<int, unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator> scored;	// <100% matches sorted by score.
	QList<unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator> tooOld;
	bool making = false;	// True if we are already making an animalia for id; it is probably the one we are waiting for.
	for(unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator gi = m_Animalia.find(id);
			gi != m_Animalia.end() && (*gi).first == id; gi++)
	{
		int matchScore = (*gi).second->VisualCompare(animalia);
		if(matchScore == 100)
		{
			// Found the animalia model with 100% matching hair and clothing.
			//if(animalia.HasVAOs())
				//return;								// No need to update animalia if it already has its VAOs; they don't change.
			(*gi).second->VAO(GLf, animalia);			// Creates the model when ready; configures 'animalia' when done.
			return;
		}
		if(matchScore != 0)
			scored.insert(matchScore, gi); 				// Only finished threads return a non-zero score.
		else
			making = true;
	}

	// Did not find the exact 100% model and we are not making a model for that id. Provide the best looking alternative.
	if(!making)
	{
		// Schedule the 100% matching model for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuAnimaliaModel* gm = new AuAnimaliaModel(id, animalia);

		// The map of alternate models is sorted by score, lowest to highest.
		// Must grab this after creating the thread or the hair and clothing is wrong.
		if(!scored.empty())
		{
			(*scored.last()).second->VAO(GLf, animalia);	// Creates the model when ready; configures 'animalia' when done.
			if(scored.size() > 1)
			{
				// Throw away the oldest one.
				unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator oldest = scored.first();
				for(QMultiMap<int, unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator>::iterator si = scored.begin()+1;
						si != scored.end(); si++)
				{
					unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator ssi = *si;
					if((*ssi).second->LastUsed() < (*oldest).second->LastUsed())
						oldest = ssi;
				}

				m_AnimaliaToDelete.append((*oldest).second);
				m_Animalia.erase(oldest);
			}
		}

		m_Animalia.insert(pair<AuId, AuAnimaliaModel*>(id, gm));
		QThreadPool::globalInstance()->start(gm, 10);			// Higher priority than everything so my body is first.
	}
	else
	{
		// The map of alternate models is sorted by score, lowest to highest.
		if(!scored.empty())
		{
			(*scored.last()).second->VAO(GLf, animalia);	// Creates the model when ready; configures 'animalia' when done.
			if(scored.size() > 1)
			{
				// Throw away the oldest one.
				unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator oldest = scored.first();
				for(QMultiMap<int, unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator>::iterator si = scored.begin()+1;
						si != scored.end(); si++)
				{
					unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator ssi = *si;
					if((*ssi).second->LastUsed() < (*oldest).second->LastUsed())
						oldest = ssi;
				}

				m_AnimaliaToDelete.append((*oldest).second);
				m_Animalia.erase(oldest);
			}
		}
	}
}

bool AuGLModelMaker::Bd(AuOpenGLFunctions& GLf, quint32 designId, quint32 empireId, AuBdRender& bdRender)
{
	// Find the design/empire combination.
	unordered_multimap<quint32, AuBdModel*, AuDesignIdHash>::iterator gi = m_Bd.find(designId);
	while(gi != m_Bd.cend() && (*gi).first == designId && (*gi).second->EmpireId() != empireId)
		gi++;
	if(gi != m_Bd.end() && (*gi).first == designId)
		return (*gi).second->VAO(GLf, bdRender);				// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuBdModel* gm = new AuBdModel(designId, empireId);
		m_Bd.insert(pair<quint32, AuBdModel*>(designId, gm));
		QThreadPool::globalInstance()->start(gm, 0);			// Lower priority than terrain so terrain gets made first.
		return false;
	}
}

bool AuGLModelMaker::LegacyTerrainReady(const AuId& worldId) const
{
	return !g_Au.IsLegacyGeneration() || m_LegacyTerrainReady.contains(worldId);
}

void AuGLModelMaker::LegacyTerrainPrepared(const AuId& worldId)
{
	if(g_Au.IsLegacyGeneration()) m_LegacyTerrainReady.insert(worldId);
}

bool AuGLModelMaker::LegacyDecorationsReady(const AuId& worldId) const
{
	return !g_Au.IsLegacyGeneration()
		|| (m_LegacyTerrainReady.contains(worldId) && m_LegacyBuildingsReady.contains(worldId));
}

void AuGLModelMaker::LegacyBuildingsPrepared(const AuId& worldId)
{
	if(g_Au.IsLegacyGeneration() && LegacyTerrainReady(worldId)) m_LegacyBuildingsReady.insert(worldId);
}

void AuGLModelMaker::DeferLegacySceneWork()
{
	if(g_Au.IsLegacyGeneration()) m_LegacySceneWorkPending = true;
}

bool AuGLModelMaker::LegacyDecorationStep()
{
	if(!g_Au.IsLegacyGeneration()) return true;
	if(!m_LegacyScUploadBudget.isValid()) m_LegacyScUploadBudget.start();
	if(m_LegacyScUploadBudget.nsecsElapsed() < 4000000) return true;
	DeferLegacySceneWork();
	return false;
}

bool AuGLModelMaker::LegacySc(AuGLEffects& re, const AuScDesign& design, QSharedPointer<AuLegacyScModel>& output)
{
	auto model = m_LegacySc.value(design.Id()).toStrongRef();
	if(!model || !model->Matches(design))
	{
		if(model) DeleteLegacySc(design.Id());
		model.reset(new AuLegacyScModel(design));
		for(auto i = m_LegacySc.begin(); i != m_LegacySc.end();)
			if(i.value().isNull()) i = m_LegacySc.erase(i); else ++i;
		m_LegacySc.insert(design.Id(), model.toWeakRef());
		for(auto i = m_LegacyScModels.begin(); i != m_LegacyScModels.end();)
			if(i->isNull()) i = m_LegacyScModels.erase(i); else ++i;
		m_LegacyScModels.append(model.toWeakRef());
		AuLegacyScModel::Start(model);
	}
	output = model;
	const bool ready = model->Upload(re, m_LegacyScUploadBudget);
	RetainLegacySc(model);
	return ready;
}

void AuGLModelMaker::RetainLegacySc(const QSharedPointer<AuLegacyScModel>& model)
{
	// Pending work is pinned by its ships/task. If all ships disappear before
	// upload, let it expire instead of keeping an unfinished busy model forever.
	if(!model->Ready()) return;
	// Ships and workers pin their own models. These references keep recently
	// used designs warm after the last ship disappears, within a soft byte cap.
	m_LegacyScKeepAlive.removeAll(model);
	m_LegacyScKeepAlive.append(model);
	quint64 bytes = 0;
	for(const auto& retained : m_LegacyScKeepAlive) bytes += retained->VertexBytes();
	while(!m_LegacyScKeepAlive.isEmpty() && (m_LegacyScKeepAlive.size() > 8 || bytes > 256 * 1024 * 1024))
		bytes -= m_LegacyScKeepAlive.takeFirst()->VertexBytes();
}

void AuGLModelMaker::DeleteLegacySc(quint32 designId)
{
	const auto model = m_LegacySc.take(designId).toStrongRef();
	if(model)
	{
		model->Cancel();
		m_LegacyScKeepAlive.removeAll(model);
	}
}

bool AuGLModelMaker::PrepareSceneSkyBox(AuGLEffects& re, const DaGalaxy& galaxy, const AuId& systemId,
	const AuPoint& viewerInSectors, auNebula& sky, std::shared_ptr<AuSceneSkyBox>& handle)
{
	if(!m_SceneSkyBoxes) m_SceneSkyBoxes.reset(new AuSceneSkyBoxCache(m_CacheEnabled));
	return m_SceneSkyBoxes->Prepare(re, galaxy, systemId, viewerInSectors, sky, handle);
}

void AuGLModelMaker::ClearSceneSkyBoxes(AuGLEffects* re)
{
	if(m_SceneSkyBoxes) m_SceneSkyBoxes->Clear(re);
	m_SceneSkyBoxes.reset();
}

void AuGLModelMaker::ClearLegacySc()
{
	for(const auto& entry : m_LegacyScModels)
	{
		const auto model = entry.toStrongRef();
		if(model) model->DeleteGL();
	}
	m_LegacySc.clear();
	m_LegacyScKeepAlive.clear();
	m_LegacyScModels.clear();
}

bool AuGLModelMaker::BdFrame(AuOpenGLFunctions& GLf, quint32 designId, COMMODITYID hullMaterial, int percentComplete,
		AuBdRender& bdRender)
{
	// Find the design/empire combination.
	unordered_multimap<quint32, AuBdFrame*, AuDesignIdHash>::iterator gi = m_BdFrame.find(designId);
	while(gi != m_BdFrame.cend() && (*gi).first == designId &&
			((*gi).second->HullMaterial() != hullMaterial ||
			 (*gi).second->PercentComplete() != percentComplete))
		gi++;
	if(gi != m_BdFrame.end() && (*gi).first == designId)
		return (*gi).second->VAO(GLf, bdRender);				// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuBdFrame* gm = new AuBdFrame(designId, hullMaterial, percentComplete);
		m_BdFrame.insert(pair<quint32, AuBdFrame*>(designId, gm));
		QThreadPool::globalInstance()->start(gm, 0);			// Lower priority than terrain so terrain gets made first.
		return false;
	}
}

// Determine the VAO id of the globe atom.
AuGLVAO AuGLModelMaker::FlatGlobeModel(AuOpenGLFunctions& GLf, const DaWorldSphere* world, float& minAltMSL, float& maxAltMSL)
{
	unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::iterator gi = m_FlatGlobes.find(world->Id());
	if(gi != m_FlatGlobes.end())
		return (*gi).second->VAO(GLf, minAltMSL, maxAltMSL);				// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuFlatGlobeModel* gm = new AuFlatGlobeModel(world->Id(), world->ModifyTime(), world->CanHaveFlora(), CacheEnabled());
		m_FlatGlobes.insert(pair<AuId, AuFlatGlobeModel*>(world->Id(), gm));
		QThreadPool::globalInstance()->start(gm, 1);			// Higher priority than ships so globe gets made first.
		return AuGLVAO();
	}
}

// Determine the VAO id of the globe atom.
void AuGLModelMaker::GlobeModel(AuOpenGLFunctions& GLf, AuAtGlobeVAO& vao, const DaWorldSphere* world)
{
	unordered_map<AuId, AuGlobeModel*, AuIdHash>::iterator gi = m_Globes.find(world->Id());
	if(gi != m_Globes.end())
		(*gi).second->VAOs(GLf, vao);										// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuGlobeModel* gm = new AuGlobeModel(world->Id(), world->ModifyTime(), world->SeaLevelRadius(), world->CanHaveFlora(),
				CacheEnabled());
		m_Globes.insert(pair<AuId, AuGlobeModel*>(world->Id(), gm));
		QThreadPool::globalInstance()->start(gm, 1);			// Higher priority than ships so globe gets made first.
	}
}

// Determine the VAO id of the globe atom.
void AuGLModelMaker::GlobeModelTri(AuOpenGLFunctions& GLf, AuGLTriVAO& vao, const DaWorldSphere* world, int triIndex,
		const AuGlobeLLTri& tri, float maxAltMSL, float minAltMSL)
{
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gi = m_GlobeTris.find(world->Id());
			gi != m_GlobeTris.end() && (*gi).first == world->Id(); gi++)
	{
		if((*gi).second->TriIndex() == triIndex)
		{
			// Grab the VAO. It could be invalid. We'll return the invalid one until we find a valid one. That way terrain updates
			// don't leave a hole in the ground until the nu patch is ready.
			vao = (*gi).second->VAO(GLf);
			if(vao.IsValid())
				return;
		}
	}

	// Did not find the specific model or the one we have is invalid. Schedule it for creation.
	// Insert a nu entry and give it to the thread pool to create the model.
	AuGlobeModelTri* gm = new AuGlobeModelTri(world->Id(), triIndex, tri, world->SeaLevelRadius(),
			world->CanHaveFlora() || world->BdHere(), maxAltMSL, minAltMSL);
	m_GlobeTris.insert(pair<AuId, AuGlobeModelTri*>(world->Id(), gm));
	QThreadPool::globalInstance()->start(gm, 1);				// Higher priority than ships so globe gets made first.
}

void AuGLModelMaker::InvalidateGlobeModelTri(const AuId& worldId, int triIndex)
{
	// Check for a valid one that is complete and an invalid one for the same index.
	// In that case we must remove the invalid one or we end up with two usable invalid ones, which is ambiguous.
	unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator ii = m_GlobeTris.end();
	unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator vi = m_GlobeTris.end();
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gi = m_GlobeTris.find(worldId);
			gi != m_GlobeTris.end() && (*gi).first == worldId; gi++)
		if((*gi).second->TriIndex() == triIndex)
		{
			// Stop if we find one that is not done.
			if(!(*gi).second->IsDoneRunning())
				break;

			if((*gi).second->IsValid())
				vi = gi;
			else
				ii = gi;
		}
	if(vi != m_GlobeTris.end() && ii != m_GlobeTris.end())
	{
		// We have two models that are usable, one is valid the other is invalid.
		// Delete the invalid one.
		(*ii).second->DeleteGL();
		delete (*ii).second;
		m_GlobeTris.erase(ii);
	}

	// Invalidate remaining ones even if they are still running.
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gi = m_GlobeTris.find(worldId);
			gi != m_GlobeTris.end() && (*gi).first == worldId; gi++)
		if((*gi).second->TriIndex() == triIndex)
			(*gi).second->SetValid(false);
}

// Determine the VAO id of the globe atom.
AuGLVAO AuGLModelMaker::FlatRingworldSectionModel(AuOpenGLFunctions& GLf, const DaWorldRingSection* world, float& minAltMSL,
		float& maxAltMSL)
{
	unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::iterator gi = m_FlatRingworldSections.find(world->Id());
	if(gi != m_FlatRingworldSections.end())
		return (*gi).second->VAO(GLf, minAltMSL, maxAltMSL);				// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuFlatGlobeModel* gm = new AuFlatGlobeModel(world->Id(), world->ModifyTime(), world->CanHaveFlora(), CacheEnabled());
		m_FlatRingworldSections.insert(pair<AuId, AuFlatGlobeModel*>(world->Id(), gm));
		QThreadPool::globalInstance()->start(gm, 1);			// Higher priority than ships so globe gets made first.
		return AuGLVAO();
	}
}

// Determine the VAO id of the globe atom.
AuGLVAO AuGLModelMaker::NearRingworldSectionModel(AuOpenGLFunctions& GLf, const DaWorldRingSection* world)
{
	// Search multi hash for the specific globe model.
	unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::iterator gi = m_NearRingworldSections.find(world->Id());
	if(gi != m_NearRingworldSections.end())
		return (*gi).second->VAO(GLf);									// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuNearGlobeModel* gm = new AuNearGlobeModel(world->Id(), world->ModifyTime(), CacheEnabled());
		m_NearRingworldSections.insert(pair<AuId, AuNearGlobeModel*>(world->Id(), gm));
		QThreadPool::globalInstance()->start(gm, 1);			// Higher priority than ships so globe gets made first.
		return AuGLVAO();
	}
}

// Determine the VAO id of the globe atom.
void AuGLModelMaker::RingworldSectionModel(AuOpenGLFunctions& GLf, AuAtGlobeVAO& vao, const DaWorldRingSection* world)
{
	unordered_map<AuId, AuGlobeModel*, AuIdHash>::iterator gi = m_RingworldSections.find(world->Id());
	if(gi != m_RingworldSections.end())
		(*gi).second->VAOs(GLf, vao);										// Creates the model when ready; returns id when done.
	else
	{
		// Did not find the specific model. Schedule it for creation.
		// Insert a nu entry and give it to the thread pool to create the model.
		AuGlobeModel* gm = new AuGlobeModel(world->Id(), world->ModifyTime(), 0, world->CanHaveFlora(), CacheEnabled());
		m_RingworldSections.insert(pair<AuId, AuGlobeModel*>(world->Id(), gm));
		QThreadPool::globalInstance()->start(gm, 1);			// Higher priority than ships so globe gets made first.
	}
}

// Determine the VAO id of the globe atom.
void AuGLModelMaker::RingworldSectionModelTri(AuOpenGLFunctions& GLf, AuGLTriVAO& vao, const DaWorldRingSection* world,
		int triIndex, const AuGlobeLLTri& tri, float maxAltMSL, float minAltMSL)
{
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gi = m_RingworldSectionTris.find(world->Id());
			gi != m_RingworldSectionTris.end() && (*gi).first == world->Id(); gi++)
	{
		if((*gi).second->TriIndex() == triIndex)
		{
			// Grab the VAO. It could be invalid. We'll return the invalid one until we find a valid one. That way terrain updates
			// don't leave a hole in the ground until the nu patch is ready.
			vao = (*gi).second->VAO(GLf);
			if(vao.IsValid())
				return;
		}
	}

	// Did not find the specific model or the one we have is invalid. Schedule it for creation.
	// Insert a nu entry and give it to the thread pool to create the model.
	AuGlobeModelTri* gm = new AuGlobeModelTri(world->Id(), triIndex, tri, 0,
			world->CanHaveFlora() || world->BdHere(), maxAltMSL, minAltMSL);
	m_RingworldSectionTris.insert(pair<AuId, AuGlobeModelTri*>(world->Id(), gm));
	QThreadPool::globalInstance()->start(gm, 1);			// Higher priority than ships so globe gets made first.
}

void AuGLModelMaker::InvalidateRingworldSectionModelTri(const AuId& worldId, int triIndex)
{
	// Check for a valid one that is complete and an invalid one for the same index.
	// In that case we must remove the invalid one or we end up with two usable invalid ones, which is ambiguous.
	unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator ii = m_RingworldSectionTris.end();
	unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator vi = m_RingworldSectionTris.end();
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gi = m_RingworldSectionTris.find(worldId);
			gi != m_RingworldSectionTris.end() && (*gi).first == worldId; gi++)
		if((*gi).second->TriIndex() == triIndex)
		{
			// Stop if we find one that is not done.
			if(!(*gi).second->IsDoneRunning())
				break;

			if((*gi).second->IsValid())
				vi = gi;
			else
				ii = gi;
		}
	if(vi != m_RingworldSectionTris.end() && ii != m_RingworldSectionTris.end())
	{
		// We have two models that are usable, one is valid the other is invalid.
		// Delete the invalid one.
		(*ii).second->DeleteGL();
		delete (*ii).second;
		m_RingworldSectionTris.erase(ii);
	}

	// Invalidate remaining ones even if they are still running.
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gi = m_RingworldSectionTris.find(worldId);
			gi != m_RingworldSectionTris.end() && (*gi).first == worldId; gi++)
		if((*gi).second->TriIndex() == triIndex)
			(*gi).second->SetValid(false);
}

void AuGLModelMaker::DeleteFloraImage(const AuId& worldId, int resourceZone)
{
	//qDebug() << "AuGLModelMaker::DeleteFloraImage" << worldId;
	// Delete flora images for all resource zones.
	for(unordered_multimap<AuId, AuFloraImage*, AuIdHash>::iterator fii = m_FloraImages.find(worldId);
			fii != m_FloraImages.end() && (*fii).first == worldId; fii++)
	{
		// The flora image is in the multi hash.
		// We must be careful with it because another thread may be running it.
		if((*fii).second->ResourceZone() == resourceZone)
		{
			m_FloraImagesToDelete.append((*fii).second);
			m_FloraImages.erase(fii);
			break;
		}
	}

	// Delete all flora images from the delete queue of runnables that are done making their models.
	QList<AuFloraImage*>::iterator fdi = m_FloraImagesToDelete.begin();
	while(fdi != m_FloraImagesToDelete.end())
	{
		if((*fdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteFloraImage" << worldId << "done running";
			// Delete the grass object. It is just data. There is no GL object associated with it.
			delete *fdi;
			fdi = m_FloraImagesToDelete.erase(fdi);
			//qDebug() << "AuGLModelMaker::DeleteFloraImage" << worldId << "terrain model deleted";
		}
		else
		{
			fdi++;
			//qDebug() << "AuGLModelMaker::DeleteFloraImage" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteFloraImage" << worldId << "done";
}

void AuGLModelMaker::DeleteFloraImages(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteFloraImages" << worldId;
	// Delete flora images for all resource zones.
	for(unordered_multimap<AuId, AuFloraImage*, AuIdHash>::iterator fii = m_FloraImages.find(worldId);
			fii != m_FloraImages.end() && (*fii).first == worldId; )
	{
		// The flora image is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_FloraImagesToDelete.append((*fii).second);
		fii = m_FloraImages.erase(fii);
	}

	// Delete all flora images from the delete queue of runnables that are done making their models.
	QList<AuFloraImage*>::iterator fdi = m_FloraImagesToDelete.begin();
	while(fdi != m_FloraImagesToDelete.end())
	{
		if((*fdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteFloraImages" << worldId << "done running";
			// Delete the grass object. It is just data. There is no GL object associated with it.
			delete *fdi;
			fdi = m_FloraImagesToDelete.erase(fdi);
			//qDebug() << "AuGLModelMaker::DeleteFloraImages" << worldId << "terrain model deleted";
		}
		else
		{
			fdi++;
			//qDebug() << "AuGLModelMaker::DeleteFloraImages" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteFloraImages" << worldId << "done";
}

void AuGLModelMaker::DeleteGrassImages(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteGrassImages" << worldId;
	// Delete grass images for all resource zones.
	for(unordered_multimap<AuId, AuGrassImages*, AuIdHash>::iterator gii = m_GrassImages.find(worldId);
			gii != m_GrassImages.end() && (*gii).first == worldId; )
	{
		// The flora image is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_GrassImagesToDelete.append((*gii).second);
		gii = m_GrassImages.erase(gii);
	}

	// Delete all flora images from the delete queue of runnables that are done making their models.
	QList<AuGrassImages*>::iterator gdi = m_GrassImagesToDelete.begin();
	while(gdi != m_GrassImagesToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteGrassImages" << worldId << "done running";
			// Delete the grass object. It is just data. There is no GL object associated with it.
			delete *gdi;
			gdi = m_GrassImagesToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteGrassImages" << worldId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteGrassImages" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteGrassImages" << worldId << "done";
}

void AuGLModelMaker::DeleteWeather(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteWeather" << worldId;
	// Delete the list object.
	unordered_map<AuId, AuWeatherData*, AuIdHash>::iterator wi = m_Wx.find(worldId);
	if(wi != m_Wx.end())
	{
		// We must be careful with it because another thread may be running it.
		m_WxToDelete.append((*wi).second);
		m_Wx.erase(wi);
	}

	// Delete all weather from the delete queue of runnables that are done making their models.
	QList<AuWeatherData*>::iterator wdi = m_WxToDelete.begin();
	while(wdi != m_WxToDelete.end())
	{
		if((*wdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteWeather" << worldId << "done running";
			// Delete the grass object. It is just data. There is no GL object associated with it.
			delete *wdi;
			wdi = m_WxToDelete.erase(wdi);
			//qDebug() << "AuGLModelMaker::DeleteWeather" << worldId << "terrain model deleted";
		}
		else
		{
			wdi++;
			//qDebug() << "AuGLModelMaker::DeleteWeather" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteWeather" << worldId << "done";
}

void AuGLModelMaker::DeleteFloraModel(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteFloraModel" << worldId;
	// Delete the display list object.
	unordered_map<AuId, AuFloraModel*, AuIdHash>::iterator fmi = m_Flora.find(worldId);
	if(fmi != m_Flora.end())
	{
		// We must be careful with it because another thread may be running it.
		m_FloraToDelete.append((*fmi).second);
		m_Flora.erase(fmi);
	}

	// Delete all grass models from the delete queue of runnables that are done making their models.
	QList<AuFloraModel*>::iterator fdi = m_FloraToDelete.begin();
	while(fdi != m_FloraToDelete.end())
	{
		if((*fdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteFloraModel" << worldId << "done running";
			// Delete the grass object. It is just data. There is no GL object associated with it.
			delete *fdi;
			fdi = m_FloraToDelete.erase(fdi);
			//qDebug() << "AuGLModelMaker::DeleteFloraModel" << worldId << "terrain model deleted";
		}
		else
		{
			fdi++;
			//qDebug() << "AuGLModelMaker::DeleteFloraModel" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteFloraModel" << worldId << "done";
}

void AuGLModelMaker::DeleteRockModel(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteRockModel" << worldId;
	// Delete the display list object.
	unordered_map<AuId, AuRockModel*, AuIdHash>::iterator rmi = m_Rock.find(worldId);
	if(rmi != m_Rock.end())
	{
		// We must be careful with it because another thread may be running it.
		m_RockToDelete.append((*rmi).second);
		m_Rock.erase(rmi);
	}

	// Delete all grass models from the delete queue of runnables that are done making their models.
	QList<AuRockModel*>::iterator fdi = m_RockToDelete.begin();
	while(fdi != m_RockToDelete.end())
	{
		if((*fdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteRockModel" << worldId << "done running";
			// Delete the grass object. It is just data. There is no GL object associated with it.
			delete *fdi;
			fdi = m_RockToDelete.erase(fdi);
			//qDebug() << "AuGLModelMaker::DeleteRockModel" << worldId << "terrain model deleted";
		}
		else
		{
			fdi++;
			//qDebug() << "AuGLModelMaker::DeleteRockModel" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteRockModel" << worldId << "done";
}

void AuGLModelMaker::DeleteNearGlobeModel(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteNearGlobeModel" << worldId;
	// Delete the display list object.
	unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::iterator gi = m_NearGlobes.find(worldId);
	if(gi != m_NearGlobes.end())
	{
		// The globe model is in the hash.
		// We must be careful with it because another thread may be running it.
		m_NearGlobesToDelete.append((*gi).second);
		m_NearGlobes.erase(gi);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuNearGlobeModel*>::iterator gdi = m_NearGlobesToDelete.begin();
	while(gdi != m_NearGlobesToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteNearGlobeModel" << worldId << "done running";
			// Delete the gl model while the context is current.
			if((*gdi)->VAOId())
				(*gdi)->VAOEx().DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteNearGlobeModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gdi;
			gdi = m_NearGlobesToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteNearGlobeModel" << worldId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteNearGlobeModel" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteNearGlobeModel" << worldId << "done";
}

void AuGLModelMaker::DeleteAnimalia(const AuId& id)
{
	//qDebug() << "AuGLModelMaker::DeleteAnimalia" << id;
	// Delete the display list object.
	unordered_multimap<AuId, AuAnimaliaModel*, AuIdHash>::iterator gi = m_Animalia.begin();
	while(gi != m_Animalia.end())
	{
		if((*gi).first == id)
		{
			// Delete all of the ones with that id.
			m_AnimaliaToDelete.append((*gi).second);
			gi = m_Animalia.erase(gi);
		}
		else
			gi++;
	}

	// Delete all animalia from the delete queue of runnables that are done making their models.
	QList<AuAnimaliaModel*>::iterator gdi = m_AnimaliaToDelete.begin();
	while(gdi != m_AnimaliaToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteAnimalia" << id << "done running";
			// Delete the gl models while the context is current.
			(*gdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteAnimalia" << id << "gl vao deleted";

			// Delete the terrain model object.
			delete *gdi;
			gdi = m_AnimaliaToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteAnimalia" << id << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteAnimalia" << id << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteAnimalia" << id << "done";
}

void AuGLModelMaker::DeleteBd(quint32 designId)
{
	//qDebug() << "AuGLModelMaker::DeleteBd" << designId;
	// Delete the display list object.
	unordered_multimap<quint32, AuBdModel*, AuDesignIdHash>::iterator gi = m_Bd.begin();
	while(gi != m_Bd.end())
	{
		if((*gi).first == designId)
		{
			// Delete all of the ones with that designId.
			m_BdToDelete.append((*gi).second);
			gi = m_Bd.erase(gi);
		}
		else
			gi++;
	}

	// Delete all models from the delete queue of runnables that are done making their models.
	QList<AuBdModel*>::iterator gdi = m_BdToDelete.begin();
	while(gdi != m_BdToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteBd" << designId << "done running";
			// Delete the gl models while the context is current.
			(*gdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteBd" << designId << "gl vao deleted";

			// Delete the model object.
			delete *gdi;
			gdi = m_BdToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteBd" << designId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteBd" << designId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteBd" << designId << "done";
}

void AuGLModelMaker::DeleteBdFrame(quint32 designId)
{
	//qDebug() << "AuGLModelMaker::DeleteBdFrame" << designId;
	// Delete the display list object.
	unordered_multimap<quint32, AuBdFrame*, AuDesignIdHash>::iterator gi = m_BdFrame.begin();
	while(gi != m_BdFrame.end())
	{
		if((*gi).first == designId)
		{
			// Delete all of the ones with that designId.
			m_BdFrameToDelete.append((*gi).second);
			gi = m_BdFrame.erase(gi);
		}
		else
			gi++;
	}

	// Delete all models from the delete queue of runnables that are done making their models.
	QList<AuBdFrame*>::iterator gdi = m_BdFrameToDelete.begin();
	while(gdi != m_BdFrameToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteBdFrame" << designId << "done running";
			// Delete the gl models while the context is current.
			(*gdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteBdFrame" << designId << "gl vao deleted";

			// Delete the model object.
			delete *gdi;
			gdi = m_BdFrameToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteBdFrame" << designId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteBdFrame" << designId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteBdFrame" << designId << "done";
}

void AuGLModelMaker::DeleteFlatGlobeModel(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteFlatGlobeModel" << worldId << "deleteCache" << deleteCache;
	// Delete the display list object.
	unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::iterator gi = m_FlatGlobes.find(worldId);
	if(gi != m_FlatGlobes.end())
	{
		// The globe model is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_FlatGlobesToDelete.append((*gi).second);
		m_FlatGlobes.erase(gi);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuFlatGlobeModel*>::iterator gdi = m_FlatGlobesToDelete.begin();
	while(gdi != m_FlatGlobesToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteFlatGlobeModel" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteFlatGlobeModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gdi;
			gdi = m_FlatGlobesToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteFlatGlobeModel" << worldId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteFlatGlobeModel" << worldId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteFlatGlobeModel" << worldId << "done";
}

void AuGLModelMaker::DeleteFlatRingworldSectionModel(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteFlatRingworldSectionModel" << worldId << "deleteCache" << deleteCache;
	// Delete the display list object.
	unordered_map<AuId, AuFlatGlobeModel*, AuIdHash>::iterator gi = m_FlatRingworldSections.find(worldId);
	if(gi != m_FlatRingworldSections.end())
	{
		// The globe model is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_FlatRingworldSectionsToDelete.append((*gi).second);
		m_FlatRingworldSections.erase(gi);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuFlatGlobeModel*>::iterator gdi = m_FlatRingworldSectionsToDelete.begin();
	while(gdi != m_FlatRingworldSectionsToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteFlatRingworldSectionModel" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteFlatRingworldSectionModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gdi;
			gdi = m_FlatRingworldSectionsToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteFlatRingworldSectionModel" << worldId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteFlatRingworldSectionModel" << worldId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteFlatRingworldSectionModel" << worldId << "done";
}

void AuGLModelMaker::DeleteGlobeModel(const AuId& worldId)
{
	m_LegacyTerrainReady.remove(worldId);
	m_LegacyBuildingsReady.remove(worldId);
	//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "deleteCache" << deleteCache;
	// Delete the display list object.
	unordered_map<AuId, AuGlobeModel*, AuIdHash>::iterator gi = m_Globes.find(worldId);
	if(gi != m_Globes.end())
	{
		// The globe model is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_GlobesToDelete.append((*gi).second);
		m_Globes.erase(gi);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuGlobeModel*>::iterator gdi = m_GlobesToDelete.begin();
	while(gdi != m_GlobesToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gdi;
			gdi = m_GlobesToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "STILL running";
		}
	}

	// Delete individual high-tessellation triangles.
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gti = m_GlobeTris.find(worldId);
			gti != m_GlobeTris.end() && (*gti).first == worldId;)
	{
		// The globe model is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_GlobeTrisToDelete.append((*gti).second);
		gti = m_GlobeTris.erase(gti);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuGlobeModelTri*>::iterator gtdi = m_GlobeTrisToDelete.begin();
	while(gtdi != m_GlobeTrisToDelete.end())
	{
		if((*gtdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gtdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gtdi;
			gtdi = m_GlobeTrisToDelete.erase(gtdi);
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "terrain model deleted";
		}
		else
		{
			(*gtdi)->StopRunning();
			gtdi++;
			//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteGlobeModel" << worldId << "done";
}

void AuGLModelMaker::DeleteGlobeModelTri(const AuId& worldId, int triIndex)
{
	//qDebug() << "AuGLModelMaker::DeleteGlobeModelTri" << worldId << "triIndex" << triIndex;
	// Delete individual high-tessellation triangles.
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gti = m_GlobeTris.find(worldId);
			gti != m_GlobeTris.end() && (*gti).first == worldId;)
	{
		if((*gti).second->TriIndex() == triIndex)
		{
			// The globe tri model is in the multi hash.
			// We must be careful with it because another thread may be running it.
			m_GlobeTrisToDelete.append((*gti).second);
			gti = m_GlobeTris.erase(gti);
		}
		else
			gti++;
	}

	// Delete all globe tri models from the delete queue of runnables that are done making their models.
	QList<AuGlobeModelTri*>::iterator gtdi = m_GlobeTrisToDelete.begin();
	while(gtdi != m_GlobeTrisToDelete.end())
	{
		if((*gtdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteGlobeModelTri" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gtdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteGlobeModelTri" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gtdi;
			gtdi = m_GlobeTrisToDelete.erase(gtdi);
			//qDebug() << "AuGLModelMaker::DeleteGlobeModelTri" << worldId << "terrain model deleted";
		}
		else
		{
			(*gtdi)->StopRunning();
			gtdi++;
			//qDebug() << "AuGLModelMaker::DeleteGlobeModelTri" << worldId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteGlobeModelTri" << worldId << "done";
}

void AuGLModelMaker::DeleteRingworldSectionModel(const AuId& worldId)
{
	m_LegacyTerrainReady.remove(worldId);
	m_LegacyBuildingsReady.remove(worldId);
	//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "deleteCache" << deleteCache;
	// Delete the display list object.
	unordered_map<AuId, AuGlobeModel*, AuIdHash>::iterator gi = m_RingworldSections.find(worldId);
	if(gi != m_RingworldSections.end())
	{
		// The globe model is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_RingworldSectionsToDelete.append((*gi).second);
		m_RingworldSections.erase(gi);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuGlobeModel*>::iterator gdi = m_RingworldSectionsToDelete.begin();
	while(gdi != m_RingworldSectionsToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gdi;
			gdi = m_RingworldSectionsToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "STILL running";
		}
	}

	// Delete individual high-tessellation triangles.
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gti = m_RingworldSectionTris.find(worldId);
			gti != m_RingworldSectionTris.end() && (*gti).first == worldId;)
	{
		// The globe model is in the multi hash.
		// We must be careful with it because another thread may be running it.
		m_RingworldSectionTrisToDelete.append((*gti).second);
		gti = m_RingworldSectionTris.erase(gti);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuGlobeModelTri*>::iterator gtdi = m_RingworldSectionTrisToDelete.begin();
	while(gtdi != m_RingworldSectionTrisToDelete.end())
	{
		if((*gtdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gtdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gtdi;
			gtdi = m_RingworldSectionTrisToDelete.erase(gtdi);
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "terrain model deleted";
		}
		else
		{
			(*gtdi)->StopRunning();
			gtdi++;
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModel" << worldId << "done";
}

void AuGLModelMaker::DeleteRingworldSectionModelTri(const AuId& worldId, int triIndex)
{
	//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModelTri" << worldId << "triIndex" << triIndex;
	// Delete individual high-tessellation triangles.
	for(unordered_multimap<AuId, AuGlobeModelTri*, AuIdHash>::iterator gti = m_RingworldSectionTris.find(worldId);
			gti != m_RingworldSectionTris.end() && (*gti).first == worldId;)
	{
		if((*gti).second->TriIndex() == triIndex)
		{
			// The globe tri model is in the multi hash.
			// We must be careful with it because another thread may be running it.
			m_RingworldSectionTrisToDelete.append((*gti).second);
			gti = m_RingworldSectionTris.erase(gti);
		}
		else
			gti++;
	}

	// Delete all globe tri models from the delete queue of runnables that are done making their models.
	QList<AuGlobeModelTri*>::iterator gtdi = m_RingworldSectionTrisToDelete.begin();
	while(gtdi != m_RingworldSectionTrisToDelete.end())
	{
		if((*gtdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModelTri" << worldId << "done running";
			// Delete the gl models while the context is current.
			(*gtdi)->DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModelTri" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gtdi;
			gtdi = m_RingworldSectionTrisToDelete.erase(gtdi);
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModelTri" << worldId << "terrain model deleted";
		}
		else
		{
			(*gtdi)->StopRunning();
			gtdi++;
			//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModelTri" << worldId << "STILL running";
		}
	}

	//qDebug() << "AuGLModelMaker::DeleteRingworldSectionModelTri" << worldId << "done";
}

void AuGLModelMaker::DeleteNearRingworldSectionModel(const AuId& worldId)
{
	//qDebug() << "AuGLModelMaker::DeleteNearRingworldSectionModel" << worldId;
	// Delete the display list object.
	unordered_map<AuId, AuNearGlobeModel*, AuIdHash>::iterator gi = m_NearRingworldSections.find(worldId);
	if(gi != m_NearRingworldSections.end())
	{
		// The globe model is in the hash.
		// We must be careful with it because another thread may be running it.
		m_NearRingworldSectionsToDelete.append((*gi).second);
		m_NearRingworldSections.erase(gi);
	}

	// Delete all globe models from the delete queue of runnables that are done making their models.
	QList<AuNearGlobeModel*>::iterator gdi = m_NearRingworldSectionsToDelete.begin();
	while(gdi != m_NearRingworldSectionsToDelete.end())
	{
		if((*gdi)->IsDoneRunning())
		{
			//qDebug() << "AuGLModelMaker::DeleteNearRingworldSectionModel" << worldId << "done running";
			// Delete the gl model while the context is current.
			if((*gdi)->VAOId())
				(*gdi)->VAOEx().DeleteGL();
			//qDebug() << "AuGLModelMaker::DeleteNearRingworldSectionModel" << worldId << "gl vao deleted";

			// Delete the terrain model object.
			delete *gdi;
			gdi = m_NearRingworldSectionsToDelete.erase(gdi);
			//qDebug() << "AuGLModelMaker::DeleteNearRingworldSectionModel" << worldId << "terrain model deleted";
		}
		else
		{
			gdi++;
			//qDebug() << "AuGLModelMaker::DeleteNearRingworldSectionModel" << worldId << "STILL running";
		}
	}
	//qDebug() << "AuGLModelMaker::DeleteNearRingworldSectionModel" << worldId << "done";
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuAnimaliaModel::AuAnimaliaModel(const AuId& animalId, const AuAnimalia& animalia) : m_Animalia(animalia)
{
	m_AnimalId = animalId;
	m_Animalia.ClearVAOs();
	m_LastUsed.Set();
	/*
	qDebug() << "AuAnimaliaModel id" << animalId
		<< "chromatid" << animalia.Chromatid()
		<< "hat" << g_Au.CommodityName(m_Animalia.WornHat())
		<< "armor" << g_Au.CommodityName(m_Animalia.WornArmor())
		<< "clothes" << g_Au.CommodityName(m_Animalia.WornClothing());
		*/
}

AuAnimaliaModel::~AuAnimaliaModel()
{
}

void AuAnimaliaModel::DeleteGL()
{
	m_Animalia.DeleteGL();
}

void AuAnimaliaModel::VAO(AuOpenGLFunctions& GLf, AuAnimalia& animalia)
{
	if(!IsDoneRunning())
		return;
	if(!m_Animalia.HasVAOs())
		m_Animalia.CreateVAOs(GLf, m_SkinMesh, m_ClothingMesh);
	if(m_Animalia.HasVAOs())
		animalia.CopyVAOs(m_Animalia);
	m_LastUsed.Set();
}

void AuAnimaliaModel::run()
{
	if(!RunStart())
		return;
	m_Animalia.CreateMeshes(m_SkinMesh, m_ClothingMesh, m_AnimalId.GetID());
	RunFinish();
}

int AuAnimaliaModel::VisualCompare(const AuAnimalia& animalia) const
{
	if(!IsDoneRunning())
		return 0;						// Return 0 when the thread is not finished.
	int c = m_Animalia.VisualCompare(animalia);
	if(!c)
		return 1;						// Only return 0 if the thread is not finished.
	return c;
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuBdModel::AuBdModel(quint32 designId, quint32 empireId)
{
	m_DesignId = designId;
	m_EmpireId = empireId;
}

void AuBdModel::DeleteGL()
{
	m_BdRender.DeleteGL();
}

bool AuBdModel::VAO(AuOpenGLFunctions& GLf, AuBdRender& bdRender)
{
	if(!IsDoneRunning())
		return false;
	if(!m_BdRender.m_VAOsCreated)
		m_BdRender.CreateVAOs(GLf);
	bdRender.CopyVAOs(m_BdRender);
	return true;
}

void AuBdModel::run()
{
	if(!RunStart())
		return;
	//qDebug() << "AuBdModel::run design" << m_DesignId << "empire" << m_EmpireId;

	// Get empire theme colors, or default theme colors if the empire doesn't exist.
	QColor themeColors[AuScFace::THEME_Count];
	const DgData& gd = g_Au.LockDataForRead();
	gd.EmpireThemeColors(EmpireId(), themeColors);
	g_Au.UnlockData();

	const DgData& sdd = g_Au.LockBdDesignsForRead();
	AuBdDesignHash::const_iterator di = sdd.m_BdDesigns->find(m_DesignId);
	if(di != sdd.m_BdDesigns->cend())
	{
		QSet<quint32> bdDesigns;
		for(AuBdDesignHash::const_iterator di = sdd.m_BdDesigns->cbegin(); di != sdd.m_BdDesigns->cend(); di++)
			bdDesigns.insert((*di).first);
		m_BdRender.PrepareForRendering((*di).second.Parts(), bdDesigns, themeColors);	// Must call before CreatePartTextures
	}
	g_Au.UnlockBdDesigns();
	RunFinish();
}

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuBdFrame::AuBdFrame(quint32 designId, COMMODITYID hullMaterial, int percentComplete)
{
	//qDebug() << "AuBdFrame::AuBdFrame design" << designId << "matl" << g_Au.CommodityName(hullMaterial) << percentComplete << "%";
	m_DesignId = designId;
	m_HullMaterial = hullMaterial;
	m_PercentComplete = percentComplete;
}

void AuBdFrame::DeleteGL()
{
	m_BdRender.DeleteGL();
}

bool AuBdFrame::VAO(AuOpenGLFunctions& GLf, AuBdRender& bdRender)
{
	if(!IsDoneRunning())
		return false;
	if(!m_BdRender.m_VAOsCreated)
		m_BdRender.CreateVAOs(GLf);
	bdRender.CopyVAOs(m_BdRender);
	return true;
}

void AuBdFrame::run()
{
	if(!RunStart())
		return;
	const DgData& sdd = g_Au.LockBdDesignsForRead();
	AuBdDesignHash::const_iterator di = sdd.m_BdDesigns->find(m_DesignId);
	if(di != sdd.m_BdDesigns->cend())
	{
		QSet<quint32> bdDesigns;
		for(AuBdDesignHash::const_iterator di = sdd.m_BdDesigns->cbegin(); di != sdd.m_BdDesigns->cend(); di++)
			bdDesigns.insert((*di).first);
		m_BdRender.PrepareForRenderingFrame((*di).second.Parts(), HullMaterial(), PercentComplete());
	}
	g_Au.UnlockBdDesigns();
	RunFinish();
}

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuFlatGlobeModel::AuFlatGlobeModel(const AuId& worldId, const AuTime& worldModTime, bool worldCanHaveFlora, bool cacheEnabled)
{
	m_CacheEnabled = cacheEnabled;
	m_MaxAltMSL = 0;
	m_MinAltMSL = 0;
	m_WorldCanHaveFlora = worldCanHaveFlora;
	m_WorldId = worldId;
	m_WorldModifyTime = worldModTime;
}

// Returns the VAO of this globe.
// Creates the model from the cache data and sets m_VAO to the result.
// Returns m_VAO, which may be 0 if it's not ready yet.
// NOTE: A gl context must be current when this function is called.
AuGLVAO AuFlatGlobeModel::VAO(AuOpenGLFunctions& GLf, float& minAltMSL, float& maxAltMSL)
{
	if(!IsDoneRunning())
		return AuGLVAO();

	if(!m_VAO.VAO() && !m_GlobeTris.isEmpty())
	{
		// Store count of triangles in the vertex array object.
		int vertices = m_GlobeTris.count()*3;

		float altRange = m_MaxAltMSL - m_MinAltMSL;			// Altitude range of all land, for altitude factor calc.
		if(m_WorldCanHaveFlora)
		{
			// Copy surface triangles into gl array buffers.
			GLfloat* globePos = new GLfloat[vertices*4];		// vertices for triangles that make up the model.
			GLfloat* globeTex = new GLfloat[vertices*4];		// texture coords, altitude, veg density for each vertex

			unsigned int globePosIdx = 0;
			unsigned int globeTexIdx = 0;
			for(QList<AuGlobeTriAltVeg>::const_iterator vi = m_GlobeTris.cbegin(); vi != m_GlobeTris.cend(); vi++)
			{
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.x;
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.y;
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.z;
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Snow;

				globeTex[globeTexIdx++] = (*vi).m_Vert0.m_TexCoord.x();
				globeTex[globeTexIdx++] = (*vi).m_Vert0.m_TexCoord.y();
				globeTex[globeTexIdx++] = ((*vi).m_Vert0.m_Altitude - m_MinAltMSL) / altRange;	// Altitude in range of 0..1.
				globeTex[globeTexIdx++] = (float)(*vi).m_Vert0.m_Vegetation/100.f;

				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.x;
				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.y;
				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.z;
				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Snow;

				globeTex[globeTexIdx++] = (*vi).m_Vert1.m_TexCoord.x();
				globeTex[globeTexIdx++] = (*vi).m_Vert1.m_TexCoord.y();
				globeTex[globeTexIdx++] = ((*vi).m_Vert1.m_Altitude - m_MinAltMSL) / altRange;	// Altitude in range of 0..1.
				globeTex[globeTexIdx++] = (float)(*vi).m_Vert1.m_Vegetation/100.f;

				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.x;
				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.y;
				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.z;
				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Snow;

				globeTex[globeTexIdx++] = (*vi).m_Vert2.m_TexCoord.x();
				globeTex[globeTexIdx++] = (*vi).m_Vert2.m_TexCoord.y();
				globeTex[globeTexIdx++] = ((*vi).m_Vert2.m_Altitude - m_MinAltMSL) / altRange;	// Altitude in range of 0..1.
				globeTex[globeTexIdx++] = (float)(*vi).m_Vert2.m_Vegetation/100.f;
			}

			// Generate vertex array(s) for this object. We only need one.
			m_VAO.CreateGL(GLf, vertices, 2);

			m_VAO.SelectGL();

			// bind buffer for vertices and copy data into buffer.
			GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(0));
			GLf.glBufferData(GL_ARRAY_BUFFER, globePosIdx*sizeof(GLfloat), globePos, GL_STATIC_DRAW);
			GLf.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, 0);		// Describe the data in the buffer.

			// bind buffer for colors and copy data into buffer.
			GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(1));
			GLf.glBufferData(GL_ARRAY_BUFFER, globeTexIdx*sizeof(GLfloat), globeTex, GL_STATIC_DRAW);
			GLf.glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, 0);		// Describe the data in the buffer.

			GLf.glBindBuffer(GL_ARRAY_BUFFER, 0);

			m_VAO.DeselectGL();

			delete [] globePos;
			delete [] globeTex;
		}
		else
		{
			// Copy surface triangles into gl array buffers.
			GLfloat* globePos = new GLfloat[vertices*4];		// vertices for triangles that make up the model.
			GLfloat* globeTex = new GLfloat[vertices*3];		// texture coords, altitude for each of the vertices

			unsigned int globePosIdx = 0;
			unsigned int globeTexIdx = 0;
			for(QList<AuGlobeTriAltVeg>::const_iterator vi = m_GlobeTris.cbegin(); vi != m_GlobeTris.cend(); vi++)
			{
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.x;
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.y;
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.z;
				globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Snow;

				globeTex[globeTexIdx++] = (*vi).m_Vert0.m_TexCoord.x();
				globeTex[globeTexIdx++] = (*vi).m_Vert0.m_TexCoord.y();
				globeTex[globeTexIdx++] = ((*vi).m_Vert0.m_Altitude - m_MinAltMSL) / altRange;	// Altitude in range of 0..1.

				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.x;
				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.y;
				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.z;
				globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Snow;

				globeTex[globeTexIdx++] = (*vi).m_Vert1.m_TexCoord.x();
				globeTex[globeTexIdx++] = (*vi).m_Vert1.m_TexCoord.y();
				globeTex[globeTexIdx++] = ((*vi).m_Vert1.m_Altitude - m_MinAltMSL) / altRange;	// Altitude in range of 0..1.

				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.x;
				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.y;
				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.z;
				globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Snow;

				globeTex[globeTexIdx++] = (*vi).m_Vert2.m_TexCoord.x();
				globeTex[globeTexIdx++] = (*vi).m_Vert2.m_TexCoord.y();
				globeTex[globeTexIdx++] = ((*vi).m_Vert2.m_Altitude - m_MinAltMSL) / altRange;	// Altitude in range of 0..1.
			}

			// Generate vertex array(s) for this object. We only need one.
			m_VAO.CreateGL(GLf, vertices, 2);

			m_VAO.SelectGL();

			// bind buffer for vertices and copy data into buffer.
			GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(0));
			GLf.glBufferData(GL_ARRAY_BUFFER, globePosIdx*sizeof(GLfloat), globePos, GL_STATIC_DRAW);
			GLf.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, 0);		// Describe the data in the buffer.

			// bind buffer for colors and copy data into buffer.
			GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(1));
			GLf.glBufferData(GL_ARRAY_BUFFER, globeTexIdx*sizeof(GLfloat), globeTex, GL_STATIC_DRAW);
			GLf.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, 0);		// Describe the data in the buffer.

			GLf.glBindBuffer(GL_ARRAY_BUFFER, 0);

			m_VAO.DeselectGL();

			delete [] globePos;
			delete [] globeTex;
		}

		// These triangles are no longer needed after the VAO has been created.
		m_GlobeTris.clear();
	}
	minAltMSL = m_MinAltMSL;
	maxAltMSL = m_MaxAltMSL;
	return m_VAO;
}

namespace
{
// Caller holds the ether lifetime guard. The private ether owns the returned
// world, its designer parent and both kinds of building sites. A world clone
// alone retains the live ether and would query live cities from this worker.
DaWorldLL* CloneTerrainWorldSnapshot(const DaWorldLL& source, AuEther& snapshot)
{
	const DaDesigner* designer = source.FindParentDesignerInEnv();
	if(designer) snapshot.AddAtom(designer->Clone());
	DaWorldLL* world = static_cast<DaWorldLL*>(source.Clone());
	snapshot.AddAtom(world);
	if(designer) world->ChangePos(AuAtomPos(designer->Id(), AuPoint(), AuPoint()));

	bool hasModernBuildings = false;
	DaAtomList children;
	source.ListNormalSubatoms(children);
	for(const DaAtom* child : children)
	{
		const bool modernBuilding = dynamic_cast<const DaBd*>(child) != nullptr;
		if(modernBuilding || dynamic_cast<const DaLegacyCity*>(child)) snapshot.AddAtom(child->Clone());
		hasModernBuildings |= modernBuilding;
	}
	if(hasModernBuildings) world->BdAdded();
	return world;
}

DaWorldLL* CloneTerrainWorldSnapshot(const AuId& worldId, AuEther& snapshot)
{
	const AuEther& live = g_Au.LockEtheriumDelete();
	const DaWorldLL* source = dynamic_cast<const DaWorldLL*>(live.FindNormalAtom(worldId));
	DaWorldLL* world = source ? CloneTerrainWorldSnapshot(*source, snapshot) : nullptr;
	g_Au.UnlockEtheriumDelete();
	return world;
}

QString LegacyTerrainCacheSuffix(const DaWorldLL& world)
{
	QVector<const DaLegacyCity*> cities;
	DaAtomList children;
	world.ListNormalSubatoms(children);
	for(const DaAtom* child : children)
		if(const auto* city = dynamic_cast<const DaLegacyCity*>(child)) cities.append(city);
	QByteArray data;
	QDataStream out(&data, QIODevice::WriteOnly); out.setVersion(QDataStream::Qt_4_1);
	out << quint32(cities.size());
	// Match sampling order too: overlapping cities can influence each other's
	// altitude blends and pavement ownership just as developments do.
	for(const auto* city : cities) out << city->Id().GetID() << city->TerrainCacheKey();
	return QStringLiteral("-legacy-sites-v1-%1").arg(QString::fromLatin1(
		QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
}
}

// This guy does the grunt work to create the model of the globe.
void AuFlatGlobeModel::run()
{
	//qDebug() << "AuFlatGlobeModel::run" << m_WorldId;
	if(!RunStart())
		return;

	Q_ASSERT(m_GlobeTris.isEmpty());

	// Hash the same private city sites used on a cache miss. World ModifyTime
	// alone cannot validate Legacy city changes, and a later live snapshot
	// could otherwise be written under the key of an earlier site state.
	const bool legacyTerrain = g_Au.IsLegacyGeneration();
	AuEther tempEther("AuFlatGlobeModel::run");
	DaWorldLL* clonedWorld = legacyTerrain ? CloneTerrainWorldSnapshot(m_WorldId, tempEther) : nullptr;
	const bool useCache = CacheEnabled() && (!legacyTerrain || clonedWorld);
	const QString cacheSuffix = clonedWorld ? LegacyTerrainCacheSuffix(*clonedWorld) : QString();
	// Try loading from cache.
	QDir cacheDir(g_Au.CacheGame());
	QString cacheFileName = cacheDir.absoluteFilePath(QString("WGF%1%2").arg(m_WorldId.GetID()).arg(cacheSuffix));
	QFile cacheFile(cacheFileName);
	if(useCache && cacheFile.open(QIODevice::ReadOnly))
	{
		// Load from cache file.
		QDataStream dsfile(&cacheFile);
		dsfile.setVersion(QDataStream::Qt_4_1);

		// Read the header from the file.
		quint8 fileType;
		quint8 fileVersion;
		QDateTime storeTime;		// Date/time the cache file was created.
		dsfile >> fileType;
		dsfile >> fileVersion;
		dsfile >> storeTime;
		storeTime.setTimeSpec(Qt::UTC);
		if(fileType == FLATGLOBE_MODEL_CACHE && fileVersion == FLATGLOBE_MODEL_VER && storeTime >= m_WorldModifyTime.UTC())
		{
			// Cache file looks good.
			// Read the compressed byte array from the file.
			QByteArray bcomp;
			dsfile >> bcomp;

			if(!bcomp.isEmpty())
			{
				// Uncompress the byte array.
				QByteArray ba = AuUncompress(bcomp, __FILE__, __LINE__,cacheFileName);

				// Read the model cache from the uncompressed byte array.
				QDataStream ds(&ba, QIODevice::ReadOnly);
				ds.setVersion(QDataStream::Qt_4_1);
				ds >> m_GlobeTris;
				ds >> m_MinAltMSL;
				ds >> m_MaxAltMSL;
				if(c_CacheDebugs)
					qDebug() << "AuFlatGlobeModel::run loaded" << m_GlobeTris.count() << m_MinAltMSL << m_MaxAltMSL;
			}
		}

		// Close the file.
		cacheFile.close();
	}

	if(m_GlobeTris.isEmpty())
	{
		// Create the models since they were not loaded from the cache.
		if(c_CacheDebugs)
			qDebug() << "AuFlatGlobeModel::run creating model";
		if(!clonedWorld) clonedWorld = CloneTerrainWorldSnapshot(m_WorldId, tempEther);
		if(clonedWorld)
		{
			DaWorldSphere* glworld = dynamic_cast<DaWorldSphere*>(clonedWorld);
			if(glworld)
			{
				// Tessellate surface for flat model.
				AuGlobeLLTriList globeTris;
				glworld->CreateSurfaceTrianglesFlat(globeTris, glworld->GroundLevelEquatorDivisions(), m_MaxAltMSL, m_MinAltMSL);

				// Create the triangles that make up the model.
				QList<AuGlobeTriAltVeg> tris;			// Triangles that make up this model.
				for(AuGlobeLLTriList::const_iterator ti = globeTris.cbegin(); ti != globeTris.cend(); ti++)
					glworld->CreateFlatGlobeVAOTriangle(m_GlobeTris, (*ti).m_LL0, (*ti).m_LL1, (*ti).m_LL2);
			}
			else
			{
				DaWorldRingSection* rsworld = dynamic_cast<DaWorldRingSection*>(clonedWorld);
				if(rsworld)
				{
					// Tessellate surface for flat model.
					AuGlobeLLTriList globeTris;
					rsworld->CreateSurfaceTriangles(globeTris, rsworld->GroundLevelEquatorDivisions(), m_MaxAltMSL, m_MinAltMSL);

					// Create the triangles that make up the model.
					QList<AuGlobeTriAltVeg> tris;			// Triangles that make up this model.
					for(AuGlobeLLTriList::const_iterator ti = globeTris.cbegin(); ti != globeTris.cend(); ti++)
						rsworld->CreateFlatGlobeVAOTriangle(m_GlobeTris, (*ti).m_LL0, (*ti).m_LL1, (*ti).m_LL2);
				}
			}

			m_WorldModifyTime = clonedWorld->ModifyTime();
		}

		// Store result in cache.
		if(useCache && !m_GlobeTris.isEmpty())
		{
			// Insure the cache folder exists.
			if(g_Au.CreateCacheGame())
			{
				// The cache folder exists.
				if(cacheFile.open(QFile::WriteOnly))
				{
					// Prepare to write to the file.
					QDataStream dsfile(&cacheFile);
					dsfile.setVersion(QDataStream::Qt_4_1);

					// Write a header to the file.
					const quint8 fileType = FLATGLOBE_MODEL_CACHE;
					const quint8 fileVersion = FLATGLOBE_MODEL_VER;
					dsfile << fileType;
					dsfile << fileVersion;
					dsfile << m_WorldModifyTime.UTC();

					// Store model cache into a byte array so it can be compressed.
					QByteArray ba;
					QDataStream ds(&ba, QIODevice::WriteOnly);
					ds.setVersion(QDataStream::Qt_4_1);
					ds << m_GlobeTris;
					ds << m_MinAltMSL;
					ds << m_MaxAltMSL;

					// Compress the byte array.
					QByteArray bcomp = qCompress(ba);

					// Write the compressed byte array to the file.
					dsfile << bcomp;

					// Close the file.
					cacheFile.close();
				}
			}
		}
	}
	RunFinish();
	//qDebug() << "AuFlatGlobeModel::run" << m_WorldId << "done.";
}

void AuFlatGlobeModel::DeleteGL()
{
	if(m_VAO.VAO())
		m_VAO.DeleteGL();
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuNearGlobeModel::AuNearGlobeModel(const AuId& worldId, const AuTime& worldModTime, bool cacheEnabled)
{
	m_CacheEnabled = cacheEnabled;
	m_WorldId = worldId;
	m_WorldModifyTime = worldModTime;
}

// Returns the VAO of this globe.
// Creates the model from the cache data and sets m_VAO to the result.
// Returns m_VAO, which may be 0 if it's not ready yet.
// NOTE: A gl context must be current when this function is called.
AuGLVAO AuNearGlobeModel::VAO(AuOpenGLFunctions& GLf)
{
	if(!IsDoneRunning())
		return AuGLVAO();

	if(!m_VAO.VAO() && !m_GlobeTris.isEmpty())
	{
		// Store count of triangles in the globe vertex array object.
		GLuint vertices = m_GlobeTris.count()*3;

		// Copy surface triangles into gl array buffers.
		GLfloat* globePos = new GLfloat[vertices*3];			// vertices for triangles that make up the model.
		GLfloat* globeN = new GLfloat[vertices*3];				// normals for vertices that make up the model.
		GLfloat* globeTex = new GLfloat[vertices*3];			// texture coords and shininess

		unsigned int globePosIdx = 0;
		unsigned int globeNIdx = 0;
		unsigned int globeTexIdx = 0;
		for(QList<AuGlobeTriTexNShineSnow>::const_iterator vi = m_GlobeTris.cbegin(); vi != m_GlobeTris.cend(); vi++)
		{
			globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.x;
			globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.y;
			globePos[globePosIdx++] = (float)(*vi).m_Vert0.m_Loc.z;

			globeN[globeNIdx++] = (float)(*vi).m_Vert0.m_N.x;
			globeN[globeNIdx++] = (float)(*vi).m_Vert0.m_N.y;
			globeN[globeNIdx++] = (float)(*vi).m_Vert0.m_N.z;

			globeTex[globeTexIdx++] = (*vi).m_Vert0.m_TexCoord.x();
			globeTex[globeTexIdx++] = (*vi).m_Vert0.m_TexCoord.y();
			globeTex[globeTexIdx++] = (*vi).m_Vert0.m_Shininess;

			globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.x;
			globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.y;
			globePos[globePosIdx++] = (float)(*vi).m_Vert1.m_Loc.z;

			globeN[globeNIdx++] = (float)(*vi).m_Vert1.m_N.x;
			globeN[globeNIdx++] = (float)(*vi).m_Vert1.m_N.y;
			globeN[globeNIdx++] = (float)(*vi).m_Vert1.m_N.z;

			globeTex[globeTexIdx++] = (*vi).m_Vert1.m_TexCoord.x();
			globeTex[globeTexIdx++] = (*vi).m_Vert1.m_TexCoord.y();
			globeTex[globeTexIdx++] = (*vi).m_Vert1.m_Shininess;

			globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.x;
			globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.y;
			globePos[globePosIdx++] = (float)(*vi).m_Vert2.m_Loc.z;

			globeN[globeNIdx++] = (float)(*vi).m_Vert2.m_N.x;
			globeN[globeNIdx++] = (float)(*vi).m_Vert2.m_N.y;
			globeN[globeNIdx++] = (float)(*vi).m_Vert2.m_N.z;

			globeTex[globeTexIdx++] = (*vi).m_Vert2.m_TexCoord.x();
			globeTex[globeTexIdx++] = (*vi).m_Vert2.m_TexCoord.y();
			globeTex[globeTexIdx++] = (*vi).m_Vert2.m_Shininess;
		}

		// Generate vertex array(s) for this object. We only need one.
		m_VAO.CreateGL(GLf, vertices, 3);
		m_VAO.SetBounds(globePos, vertices, 3);

		// Select vertex array to construct.
		m_VAO.SelectGL();

		// bind buffer for vertices and copy data into buffer.
		GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(0));
		GLf.glBufferData(GL_ARRAY_BUFFER, globePosIdx*sizeof(GLfloat), globePos, GL_STATIC_DRAW);
		GLf.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);		// Describe the data in the buffer.

		// bind buffer for normals and copy data into buffer.
		GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(1));
		GLf.glBufferData(GL_ARRAY_BUFFER, globeNIdx*sizeof(GLfloat), globeN, GL_STATIC_DRAW);
		GLf.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, 0);		// Describe the data in the buffer.

		// bind buffer for colors and copy data into buffer.
		GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(2));
		GLf.glBufferData(GL_ARRAY_BUFFER, globeTexIdx*sizeof(GLfloat), globeTex, GL_STATIC_DRAW);
		GLf.glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 0, 0);		// Describe the data in the buffer.

		GLf.glBindBuffer(GL_ARRAY_BUFFER, 0);

		// Disable the vertex array object.
		m_VAO.DeselectGL();

		delete [] globePos;
		delete [] globeN;
		delete [] globeTex;

		// These triangles are no longer needed after the VAO has been created.
		m_GlobeTris.clear();
	}
	return m_VAO;
}

// This guy does the grunt work to create the model of the globe.
void AuNearGlobeModel::run()
{
	//qDebug() << "AuNearGlobeModel::run" << m_WorldId;
	if(!RunStart())
		return;
	Q_ASSERT(m_GlobeTris.isEmpty());

	const bool legacyTerrain = g_Au.IsLegacyGeneration();
	AuEther tempEther("AuNearGlobeModel::run");
	DaWorldLL* clonedWorld = legacyTerrain ? CloneTerrainWorldSnapshot(m_WorldId, tempEther) : nullptr;
	const bool useCache = CacheEnabled() && (!legacyTerrain || clonedWorld);
	const QString cacheSuffix = clonedWorld ? LegacyTerrainCacheSuffix(*clonedWorld) : QString();
	// Try loading from cache.
	QDir cacheDir(g_Au.CacheGame());
	QString cacheFileName = cacheDir.absoluteFilePath(QString("WGN%1%2").arg(m_WorldId.GetID()).arg(cacheSuffix));
	QFile cacheFile(cacheFileName);
	if(useCache && cacheFile.open(QIODevice::ReadOnly))
	{
		// Load from cache file.
		QDataStream dsfile(&cacheFile);
		dsfile.setVersion(QDataStream::Qt_4_1);

		// Read the header from the file.
		quint8 fileType;
		quint8 fileVersion;
		QDateTime storeTime;		// Date/time the cache file was created.
		dsfile >> fileType;
		dsfile >> fileVersion;
		dsfile >> storeTime;
		storeTime.setTimeSpec(Qt::UTC);
		if(fileType == NEARGLOBE_MODEL_CACHE && fileVersion == NEARGLOBE_MODEL_VER && storeTime >= m_WorldModifyTime.UTC())
		{
			// Cache file looks good.
			// Read the compressed byte array from the file.
			QByteArray bcomp;
			dsfile >> bcomp;

			if(!bcomp.isEmpty())
			{
				// Uncompress the byte array.
				QByteArray ba = AuUncompress(bcomp, __FILE__, __LINE__,cacheFileName);

				// Read the model cache from the uncompressed byte array.
				QDataStream ds(&ba, QIODevice::ReadOnly);
				ds.setVersion(QDataStream::Qt_4_1);
				ds >> m_GlobeTris;
				if(c_CacheDebugs)
					qDebug() << "AuNearGlobeModel::run loaded" << m_GlobeTris.count();
			}
		}

		// Close the file.
		cacheFile.close();
	}

	if(m_GlobeTris.isEmpty())
	{
		// Create the models since they were not loaded from the cache.
		if(c_CacheDebugs)
			qDebug() << "AuNearGlobeModel::run creating";
		if(!clonedWorld) clonedWorld = CloneTerrainWorldSnapshot(m_WorldId, tempEther);
		if(clonedWorld)
		{
			clonedWorld->CreateNearGlobeSurfaceTriangles(m_GlobeTris);

			m_WorldModifyTime = clonedWorld->ModifyTime();
		}

		// Store result in cache.
		if(useCache && !m_GlobeTris.isEmpty())
		{
			// Insure the cache folder exists.
			if(g_Au.CreateCacheGame())
			{
				// The cache folder exists.
				if(cacheFile.open(QFile::WriteOnly))
				{
					// Prepare to write to the file.
					QDataStream dsfile(&cacheFile);
					dsfile.setVersion(QDataStream::Qt_4_1);

					// Write a header to the file.
					const quint8 fileType = NEARGLOBE_MODEL_CACHE;
					const quint8 fileVersion = NEARGLOBE_MODEL_VER;
					dsfile << fileType;
					dsfile << fileVersion;
					dsfile << m_WorldModifyTime.UTC();

					// Store model cache into a byte array so it can be compressed.
					QByteArray ba;
					QDataStream ds(&ba, QIODevice::WriteOnly);
					ds.setVersion(QDataStream::Qt_4_1);
					ds << m_GlobeTris;

					// Compress the byte array.
					QByteArray bcomp = qCompress(ba);

					// Write the compressed byte array to the file.
					dsfile << bcomp;

					// Close the file.
					cacheFile.close();
				}
			}
		}
	}
	RunFinish();
	//qDebug() << "AuNearGlobeModel::run" << m_WorldId << "done.";
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

namespace
{
inline GLfloat CleanZeroFloat(GLfloat f)
{
	return f == 0.f ? 0.f : f;
}

void BuildSphereSpatialChunks(const GLfloat* posData, int posStride, const QVector<GLuint>& rawIndices,
		QVector<GLuint>& outIndices, QVector<AuGLVAOChunk>& outChunks,
		AuPoint& boundsMin, AuPoint& boundsMax, bool& boundsValid, int latBands, int lonBands)
{
	outIndices.clear();
	outChunks.clear();
	boundsValid = false;
	if(rawIndices.isEmpty())
		return;

	QVector<QVector<GLuint> > buckets(latBands * lonBands);
	for(int k = 0; k + 2 < rawIndices.size(); k += 3)
	{
		const GLuint i0 = rawIndices.at(k);
		const GLuint i1 = rawIndices.at(k + 1);
		const GLuint i2 = rawIndices.at(k + 2);
		const double cx = double(posData[i0 * posStride]) + double(posData[i1 * posStride]) + double(posData[i2 * posStride]);
		const double cy = double(posData[i0 * posStride + 1]) + double(posData[i1 * posStride + 1]) + double(posData[i2 * posStride + 1]);
		const double cz = double(posData[i0 * posStride + 2]) + double(posData[i1 * posStride + 2]) + double(posData[i2 * posStride + 2]);
		const double len = std::sqrt(cx * cx + cy * cy + cz * cz);
		int latBin = 0, lonBin = 0;
		if(len > 1.e-6)
		{
			const double lat = std::asin(qBound(-1.0, cy / len, 1.0));
			const double lon = std::atan2(cx, cz);
			latBin = qBound(0, static_cast<int>((lat + PI * 0.5) / PI * latBands), latBands - 1);
			lonBin = qBound(0, static_cast<int>((lon + PI) / (2.0 * PI) * lonBands), lonBands - 1);
		}
		QVector<GLuint>& bucket = buckets[latBin * lonBands + lonBin];
		bucket.append(i0);
		bucket.append(i1);
		bucket.append(i2);
	}

	outIndices.reserve(rawIndices.size());
	outChunks.reserve(latBands * lonBands);
	for(int b = 0; b < buckets.size(); ++b)
	{
		const QVector<GLuint>& bucket = buckets.at(b);
		if(bucket.isEmpty())
			continue;

		AuGLVAOChunk chunk;
		chunk.firstIndex = static_cast<GLuint>(outIndices.size());
		chunk.indexCount = static_cast<GLsizei>(bucket.size());

		const GLuint firstV = bucket.at(0);
		AuPoint bMin(posData[firstV * posStride], posData[firstV * posStride + 1], posData[firstV * posStride + 2]);
		AuPoint bMax(bMin);
		AuPoint dirSum(0.0, 0.0, 0.0);
		for(int k = 0; k < bucket.size(); ++k)
		{
			const GLuint vi = bucket.at(k);
			const double x = posData[vi * posStride];
			const double y = posData[vi * posStride + 1];
			const double z = posData[vi * posStride + 2];
			if(x < bMin.x) bMin.x = x;
			if(y < bMin.y) bMin.y = y;
			if(z < bMin.z) bMin.z = z;
			if(x > bMax.x) bMax.x = x;
			if(y > bMax.y) bMax.y = y;
			if(z > bMax.z) bMax.z = z;
			const double vLen = std::sqrt(x * x + y * y + z * z);
			if(vLen > 1.e-6)
			{
				dirSum.x += x / vLen;
				dirSum.y += y / vLen;
				dirSum.z += z / vLen;
			}
		}
		chunk.boundsMin = bMin;
		chunk.boundsMax = bMax;

		const double dirLen = dirSum.Length();
		if(dirLen > 1.e-6)
		{
			chunk.sphereDir = dirSum / dirLen;
			double minDot = 1.0;
			for(int k = 0; k < bucket.size(); ++k)
			{
				const GLuint vi = bucket.at(k);
				const double x = posData[vi * posStride];
				const double y = posData[vi * posStride + 1];
				const double z = posData[vi * posStride + 2];
				const double vLen = std::sqrt(x * x + y * y + z * z);
				if(vLen > 1.e-6)
				{
					const double d = (chunk.sphereDir.x * x + chunk.sphereDir.y * y + chunk.sphereDir.z * z) / vLen;
					if(d < minDot)
						minDot = d;
				}
			}
			minDot = qBound(-1.0, minDot - 1.e-4, 1.0);
			chunk.cosRadius = static_cast<float>(minDot);
			chunk.sinRadius = static_cast<float>(std::sqrt(qMax(0.0, 1.0 - minDot * minDot)));
		}
		else
		{
			chunk.sphereDir = AuPoint(0.0, 1.0, 0.0);
			chunk.cosRadius = -1.f;
			chunk.sinRadius = 0.f;
		}

		if(!boundsValid)
		{
			boundsMin = bMin;
			boundsMax = bMax;
			boundsValid = true;
		}
		else
		{
			boundsMin.x = qMin(boundsMin.x, bMin.x);
			boundsMin.y = qMin(boundsMin.y, bMin.y);
			boundsMin.z = qMin(boundsMin.z, bMin.z);
			boundsMax.x = qMax(boundsMax.x, bMax.x);
			boundsMax.y = qMax(boundsMax.y, bMax.y);
			boundsMax.z = qMax(boundsMax.z, bMax.z);
		}

		outIndices += bucket;
		outChunks.append(chunk);
	}
}

void BuildAABBSpatialChunks(const GLfloat* posData, int posStride, int vertCount, const QVector<GLuint>& rawIndices,
		QVector<GLuint>& outIndices, QVector<AuGLVAOChunk>& outChunks,
		AuPoint& boundsMin, AuPoint& boundsMax, bool& boundsValid, int gridDivs)
{
	outIndices.clear();
	outChunks.clear();
	boundsValid = false;
	if(vertCount <= 0 || rawIndices.isEmpty())
		return;

	boundsMin = AuPoint(posData[0], posData[1], posData[2]);
	boundsMax = boundsMin;
	for(int v = 1; v < vertCount; ++v)
	{
		const double x = posData[v * posStride];
		const double y = posData[v * posStride + 1];
		const double z = posData[v * posStride + 2];
		if(x < boundsMin.x) boundsMin.x = x;
		if(y < boundsMin.y) boundsMin.y = y;
		if(z < boundsMin.z) boundsMin.z = z;
		if(x > boundsMax.x) boundsMax.x = x;
		if(y > boundsMax.y) boundsMax.y = y;
		if(z > boundsMax.z) boundsMax.z = z;
	}
	boundsValid = true;

	const double ext[3] = { boundsMax.x - boundsMin.x, boundsMax.y - boundsMin.y, boundsMax.z - boundsMin.z };
	int minAxis = 0;
	if(ext[1] < ext[minAxis]) minAxis = 1;
	if(ext[2] < ext[minAxis]) minAxis = 2;
	const int axis0 = (minAxis == 0) ? 1 : 0;
	const int axis1 = (minAxis == 2) ? 1 : 2;
	const double min0 = (axis0 == 0) ? boundsMin.x : (axis0 == 1 ? boundsMin.y : boundsMin.z);
	const double min1 = (axis1 == 0) ? boundsMin.x : (axis1 == 1 ? boundsMin.y : boundsMin.z);
	const double inv0 = ext[axis0] > 1.e-6 ? double(gridDivs) / ext[axis0] : 0.0;
	const double inv1 = ext[axis1] > 1.e-6 ? double(gridDivs) / ext[axis1] : 0.0;

	QVector<QVector<GLuint> > buckets(gridDivs * gridDivs);
	for(int k = 0; k + 2 < rawIndices.size(); k += 3)
	{
		const GLuint i0 = rawIndices.at(k);
		const GLuint i1 = rawIndices.at(k + 1);
		const GLuint i2 = rawIndices.at(k + 2);
		const double c0 = (double(posData[i0 * posStride + axis0]) + double(posData[i1 * posStride + axis0])
				+ double(posData[i2 * posStride + axis0])) / 3.0;
		const double c1 = (double(posData[i0 * posStride + axis1]) + double(posData[i1 * posStride + axis1])
				+ double(posData[i2 * posStride + axis1])) / 3.0;
		const int b0 = qBound(0, static_cast<int>((c0 - min0) * inv0), gridDivs - 1);
		const int b1 = qBound(0, static_cast<int>((c1 - min1) * inv1), gridDivs - 1);
		QVector<GLuint>& bucket = buckets[b1 * gridDivs + b0];
		bucket.append(i0);
		bucket.append(i1);
		bucket.append(i2);
	}

	outIndices.reserve(rawIndices.size());
	outChunks.reserve(gridDivs * gridDivs);
	for(int b = 0; b < buckets.size(); ++b)
	{
		const QVector<GLuint>& bucket = buckets.at(b);
		if(bucket.isEmpty())
			continue;

		AuGLVAOChunk chunk;
		chunk.firstIndex = static_cast<GLuint>(outIndices.size());
		chunk.indexCount = static_cast<GLsizei>(bucket.size());

		const GLuint firstV = bucket.at(0);
		AuPoint bMin(posData[firstV * posStride], posData[firstV * posStride + 1], posData[firstV * posStride + 2]);
		AuPoint bMax(bMin);
		for(int k = 0; k < bucket.size(); ++k)
		{
			const GLuint vi = bucket.at(k);
			const double x = posData[vi * posStride];
			const double y = posData[vi * posStride + 1];
			const double z = posData[vi * posStride + 2];
			if(x < bMin.x) bMin.x = x;
			if(y < bMin.y) bMin.y = y;
			if(z < bMin.z) bMin.z = z;
			if(x > bMax.x) bMax.x = x;
			if(y > bMax.y) bMax.y = y;
			if(z > bMax.z) bMax.z = z;
		}
		chunk.boundsMin = bMin;
		chunk.boundsMax = bMax;
		chunk.sphereDir = AuPoint(0.0, 1.0, 0.0);
		chunk.cosRadius = -1.f;
		chunk.sinRadius = 0.f;

		outIndices += bucket;
		outChunks.append(chunk);
	}
}

void ReorderInterleavedVertices(QVector<GLfloat>& verts, int floatStride, QVector<GLuint>& indices)
{
	const int vertCount = verts.size() / floatStride;
	if(vertCount <= 0 || indices.isEmpty())
		return;
	const GLuint kUnused = ~GLuint(0);
	QVector<GLuint> remap(vertCount, kUnused);
	QVector<GLfloat> reordered;
	reordered.reserve(verts.size());
	GLuint nextIdx = 0;
	const GLfloat* src = verts.constData();
	for(int k = 0; k < indices.size(); ++k)
	{
		const GLuint oldIdx = indices.at(k);
		GLuint mapped = remap.at(oldIdx);
		if(mapped == kUnused)
		{
			mapped = nextIdx++;
			remap[oldIdx] = mapped;
			const GLfloat* v = src + static_cast<size_t>(oldIdx) * floatStride;
			for(int c = 0; c < floatStride; ++c)
				reordered.append(v[c]);
		}
		indices[k] = mapped;
	}
	verts.swap(reordered);
}
}

AuGlobeModel::AuGlobeModel(const AuId& worldId, const AuTime& worldModTime, float worldRadius, bool worldCanHaveFlora,
		bool cacheEnabled)
{
	m_CacheEnabled = cacheEnabled;
	m_PreparedBoundsValid = false;
	m_WorldCanHaveFlora = worldCanHaveFlora;
	m_WorldId = worldId;
	m_WorldModifyTime = worldModTime;
	m_WorldRadius = worldRadius;
}

void AuGlobeModel::PrepareIndexedLowMesh()
{
	if(m_GlobeTris.isEmpty())
		return;

	struct LowVertKey
	{
		GLfloat v[11];
		bool operator==(const LowVertKey& o) const { return !std::memcmp(v, o.v, sizeof v); }
	};
	struct LowVertHash
	{
		size_t operator()(const LowVertKey& k) const { return qHashBits(k.v, sizeof k.v); }
	};

	const int triCount = m_GlobeTris.count();
	const float fMinHeight = m_WorldRadius + m_VAO.m_MinAltMSL;
	const float altRange = m_VAO.m_MaxAltMSL - m_VAO.m_MinAltMSL;

	std::unordered_map<LowVertKey, GLuint, LowVertHash> seen;
	seen.reserve(triCount);
	m_PreparedVerts.clear();
	m_PreparedVerts.reserve((triCount / 2 + 64) * 11);

	QVector<GLuint> rawIndices;
	rawIndices.reserve(triCount * 3);

	auto addVert = [&](const AuGlobeVertAltVegN& vert) -> GLuint
	{
		const LowVertKey key = {{
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Loc.x)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Loc.y)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Loc.z)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Snow)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_N.x)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_N.y)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_N.z)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_TexCoord.x())),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_TexCoord.y())),
			CleanZeroFloat(static_cast<GLfloat>((vert.m_Altitude - fMinHeight) / altRange)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Vegetation) / 100.f)
		}};
		auto it = seen.find(key);
		if(it != seen.end())
			return it->second;

		const GLuint idx = static_cast<GLuint>(m_PreparedVerts.size() / 11);
		seen.emplace(key, idx);
		for(int c = 0; c < 11; ++c)
			m_PreparedVerts.append(key.v[c]);
		return idx;
	};

	for(QList<AuGlobeTriAltVegN>::const_iterator vi = m_GlobeTris.cbegin(); vi != m_GlobeTris.cend(); ++vi)
	{
		rawIndices.append(addVert((*vi).m_Vert0));
		rawIndices.append(addVert((*vi).m_Vert1));
		rawIndices.append(addVert((*vi).m_Vert2));
	}

	if(m_WorldRadius > 0.f)
		BuildSphereSpatialChunks(m_PreparedVerts.constData(), 11, rawIndices, m_PreparedIndices, m_VAO.m_LowChunks,
				m_PreparedBoundsMin, m_PreparedBoundsMax, m_PreparedBoundsValid, 12, 24);
	else
		BuildAABBSpatialChunks(m_PreparedVerts.constData(), 11, m_PreparedVerts.size() / 11, rawIndices, m_PreparedIndices,
				m_VAO.m_LowChunks, m_PreparedBoundsMin, m_PreparedBoundsMax, m_PreparedBoundsValid, 4);

	ReorderInterleavedVertices(m_PreparedVerts, 11, m_PreparedIndices);
	m_GlobeTris.clear();
}

// Returns the VAO of this globe.
// Creates the model from the cache data and sets m_VAO to the result.
// Returns m_VAO, which may be 0 if it's not ready yet.
// NOTE: A gl context must be current when this function is called.
void AuGlobeModel::VAOs(AuOpenGLFunctions& GLf, AuAtGlobeVAO& vaos)
{
	if(!IsDoneRunning())
		return;

	if(!m_VAO.m_Low.VAO() && !m_PreparedIndices.isEmpty())
	{
		const GLuint vertices = static_cast<GLuint>(m_PreparedVerts.size() / 11);
		const GLsizei stride = static_cast<GLsizei>(11 * sizeof(GLfloat));
		m_VAO.m_Low.CreateGL(GLf, vertices, 3);
		if(m_PreparedBoundsValid)
			m_VAO.m_Low.SetBounds(m_PreparedBoundsMin, m_PreparedBoundsMax);

		m_VAO.m_Low.SelectGL();

		GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.m_Low.Buffer(0));
		GLf.glBufferData(GL_ARRAY_BUFFER, m_PreparedVerts.size() * sizeof(GLfloat), m_PreparedVerts.constData(), GL_STATIC_DRAW);
		GLf.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride, 0);
		GLf.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(4 * sizeof(GLfloat)));
		GLf.glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(7 * sizeof(GLfloat)));

		GLf.glBindBuffer(GL_ARRAY_BUFFER, 0);
		m_VAO.m_Low.DeselectGL();

		m_VAO.m_Low.SetIndices(m_PreparedIndices);

		m_PreparedVerts.clear();
		m_PreparedIndices.clear();
	}

	// Return the VAOs and the large terrain triangles for the globe. Each large terrain triangle is the basis for the high
	// tessellation patches of the globe, which are only created as needed.
	vaos.m_Low = m_VAO.m_Low;
	vaos.m_LowChunks = m_VAO.m_LowChunks;
	vaos.m_MaxAltMSL = m_VAO.m_MaxAltMSL;
	vaos.m_MinAltMSL = m_VAO.m_MinAltMSL;
	vaos.m_TerrainTris = m_VAO.m_TerrainTris;
}

// This guy does the grunt work to create the model of the globe.
void AuGlobeModel::run()
{
	//qDebug() << "AuGlobeModel::run" << m_WorldId;
	if(!RunStart())
		return;
	Q_ASSERT(m_GlobeTris.isEmpty());

	const bool legacyTerrain = g_Au.IsLegacyGeneration();
	AuEther tempEther("AuGlobeModel::run");
	DaWorldLL* clonedWorld = legacyTerrain ? CloneTerrainWorldSnapshot(m_WorldId, tempEther) : nullptr;
	const bool useCache = CacheEnabled() && (!legacyTerrain || clonedWorld);
	const QString cacheSuffix = clonedWorld ? LegacyTerrainCacheSuffix(*clonedWorld) : QString();
	// Try loading from cache.
	QDir cacheDir(g_Au.CacheGame());
	QString cacheFileName = cacheDir.absoluteFilePath(QString("WGA%1%2").arg(m_WorldId.GetID()).arg(cacheSuffix));
	QFile cacheFile(cacheFileName);
	if(useCache && cacheFile.open(QIODevice::ReadOnly))
	{
		// Load from cache file.
		QDataStream dsfile(&cacheFile);
		dsfile.setVersion(QDataStream::Qt_4_1);

		// Read the header from the file.
		quint8 fileType;
		quint8 fileVersion;
		QDateTime storeTime;		// Date/time the cache file was created.
		dsfile >> fileType;
		dsfile >> fileVersion;
		dsfile >> storeTime;
		storeTime.setTimeSpec(Qt::UTC);
		if(fileType == ATGLOBE_MODEL_CACHE && fileVersion == ATGLOBE_MODEL_VER && storeTime >= m_WorldModifyTime.UTC())
		{
			// Cache file looks good.
			// Read the compressed byte array from the file.
			QByteArray bcomp;
			dsfile >> bcomp;

			if(!bcomp.isEmpty())
			{
				// Uncompress the byte array.
				QByteArray ba = AuUncompress(bcomp, __FILE__, __LINE__,cacheFileName);

				// Read the model cache from the uncompressed byte array.
				QDataStream ds(&ba, QIODevice::ReadOnly);
				ds.setVersion(QDataStream::Qt_4_1);
				ds >> m_GlobeTris;
				ds >> m_WorldCanHaveFlora;
				ds >> m_WorldRadius;
				ds >> m_VAO.m_TerrainTris;
				ds >> m_VAO.m_MinAltMSL;
				ds >> m_VAO.m_MaxAltMSL;
				if(c_CacheDebugs)
					qDebug() << "AuGlobeModel::run loaded" << m_VAO.m_MinAltMSL << m_VAO.m_MaxAltMSL
						<< "globeTris" << m_GlobeTris.count() << "rad" << m_WorldRadius;
				/*
				int videx = 0;
				for(QList<AuGlobeTriAltVegN>::const_iterator vi = m_GlobeTris.cbegin(); vi != m_GlobeTris.cend(); vi++, videx++)
				{
					if((*vi).m_Vert0.m_Altitude < m_VAO.m_MinAltMSL+m_WorldRadius)
						qDebug() << "vert0" << videx << "alt" << (*vi).m_Vert0.m_Altitude << "TOO LOW";
					else if((*vi).m_Vert0.m_Altitude > m_VAO.m_MaxAltMSL+m_WorldRadius)
						qDebug() << "vert0" << videx << "alt" << (*vi).m_Vert0.m_Altitude << "TOO HIGH"
							<< ((*vi).m_Vert0.m_Altitude - (m_VAO.m_MaxAltMSL + m_WorldRadius));

					if((*vi).m_Vert1.m_Altitude < m_VAO.m_MinAltMSL+m_WorldRadius)
						qDebug() << "vert1" << videx << "alt" << (*vi).m_Vert1.m_Altitude << "TOO LOW";
					else if((*vi).m_Vert1.m_Altitude > m_VAO.m_MaxAltMSL+m_WorldRadius)
						qDebug() << "vert1" << videx << "alt" << (*vi).m_Vert1.m_Altitude << "TOO HIGH"
							<< ((*vi).m_Vert1.m_Altitude - (m_VAO.m_MaxAltMSL + m_WorldRadius));

					if((*vi).m_Vert2.m_Altitude < m_VAO.m_MinAltMSL+m_WorldRadius)
						qDebug() << "vert2" << videx << "alt" << (*vi).m_Vert2.m_Altitude << "TOO LOW";
					else if((*vi).m_Vert2.m_Altitude > m_VAO.m_MaxAltMSL+m_WorldRadius)
						qDebug() << "vert2" << videx << "alt" << (*vi).m_Vert2.m_Altitude << "TOO HIGH"
							<< ((*vi).m_Vert2.m_Altitude - (m_VAO.m_MaxAltMSL + m_WorldRadius));
				}
				*/
			}
		}

		// Close the file.
		cacheFile.close();
	}

	if(m_GlobeTris.isEmpty())
	{
		// Create the models since they were not loaded from the cache.
		if(c_CacheDebugs)
			qDebug() << "AuGlobeModel::run creating";
		if(!clonedWorld) clonedWorld = CloneTerrainWorldSnapshot(m_WorldId, tempEther);
		if(clonedWorld)
		{
			// Create terrain triangles array that will be used when making high tessellation patches on the globe.
			clonedWorld->CreateAtSurfaceTriangles(m_VAO.m_TerrainTris);

			// Create the low tessellation of the at-globe model.
			clonedWorld->CreateAtGlobeSurfaceTriangles(m_GlobeTris, m_VAO.m_MaxAltMSL, m_VAO.m_MinAltMSL);

			//qDebug() << "AuGlobeModel::run" << m_VAO.m_MaxAltMSL << m_VAO.m_MinAltMSL;
			m_WorldModifyTime = clonedWorld->ModifyTime();
		}

		// Store result in cache.
		if(useCache && !m_GlobeTris.isEmpty())
		{
			// Insure the cache folder exists.
			if(g_Au.CreateCacheGame())
			{
				// The cache folder exists.
				if(cacheFile.open(QFile::WriteOnly))
				{
					// Prepare to write to the file.
					QDataStream dsfile(&cacheFile);
					dsfile.setVersion(QDataStream::Qt_4_1);

					// Write a header to the file.
					const quint8 fileType = ATGLOBE_MODEL_CACHE;
					const quint8 fileVersion = ATGLOBE_MODEL_VER;
					dsfile << fileType;
					dsfile << fileVersion;
					dsfile << m_WorldModifyTime.UTC();

					// Store model cache into a byte array so it can be compressed.
					QByteArray ba;
					QDataStream ds(&ba, QIODevice::WriteOnly);
					ds.setVersion(QDataStream::Qt_4_1);
					ds << m_GlobeTris;
					ds << m_WorldCanHaveFlora;
					ds << m_WorldRadius;
					ds << m_VAO.m_TerrainTris;
					ds << m_VAO.m_MinAltMSL;
					ds << m_VAO.m_MaxAltMSL;

					// Compress the byte array.
					QByteArray bcomp = qCompress(ba);

					// Write the compressed byte array to the file.
					dsfile << bcomp;

					// Close the file.
					cacheFile.close();
				}
			}
		}
	}
	if(!m_Killed && !m_GlobeTris.isEmpty())
		PrepareIndexedLowMesh();
	RunFinish();
	//qDebug() << "AuGlobeModel::run" << m_WorldId << "done.";
}

void AuGlobeModel::DeleteGL()
{
	// Delete the low tessellation model of the globe.
	if(m_VAO.m_Low.VAO())
		m_VAO.m_Low.DeleteGL();
	m_VAO.m_LowChunks.clear();
	m_PreparedVerts.clear();
	m_PreparedIndices.clear();

	// Delete the high tessellation model patches of the globe.
	if(!m_VAO.m_TriVAOs.empty())
	{
		qDebug() << "AuGlobeModel::DeleteGL triVAOs" << m_VAO.m_TriVAOs.size() << "EXPECTING NONE";
		for(unordered_map<int, AuGLTriVAO, AuTriHash>::iterator tvi = m_VAO.m_TriVAOs.begin(); tvi != m_VAO.m_TriVAOs.end(); tvi++)
			if((*tvi).second.VAO())
				(*tvi).second.DeleteGL();
	}
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuGlobeModelTri::AuGlobeModelTri(const AuId& worldId, int triIndex, const AuGlobeLLTri& tri, float worldRadius,
		bool worldCanHaveFlora, float maxAltMSL, float minAltMSL)
{
	m_PreparedBoundsValid = false;
	m_PreparedLegacyRoadPaint = false;
	m_MaxAltMSL = maxAltMSL;
	m_MinAltMSL = minAltMSL;
	m_TerrainTri = tri;
	m_TriIndex = triIndex;
	m_WorldCanHaveFlora = worldCanHaveFlora;
	m_WorldId = worldId;
	m_WorldRadius = worldRadius;
}

void AuGlobeModelTri::PrepareIndexedTriMesh(bool legacyRoadPaint)
{
	if(m_GlobeTris.isEmpty())
		return;

	struct TriVertKey
	{
		GLfloat v[26];
		bool operator==(const TriVertKey& o) const { return !std::memcmp(v, o.v, sizeof v); }
	};
	struct TriVertHash
	{
		size_t operator()(const TriVertKey& k) const { return qHashBits(k.v, sizeof k.v); }
	};

	const int triCount = m_GlobeTris.count();
	const float fMinHeight = m_WorldRadius + m_MinAltMSL;
	const float altRange = m_MaxAltMSL - m_MinAltMSL;
	const int floatStride = legacyRoadPaint ? 26 : 14;

	m_PreparedLegacyRoadPaint = legacyRoadPaint;
	std::unordered_map<TriVertKey, GLuint, TriVertHash> seen;
	seen.reserve(triCount);
	m_PreparedVerts.clear();
	m_PreparedIndices.clear();
	m_PreparedBoundsValid = false;
	m_PreparedVerts.reserve((triCount / 2 + 128) * floatStride);
	m_PreparedIndices.reserve(triCount * 3);

	auto addVert = [&](const AuGlobeVertAltVegNPave& vert, const QVector4D& roadPaint,
		const QVector4D& roadPaint2, const QVector4D& roadJunction) -> GLuint
	{
		const TriVertKey key = {{
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Loc.x)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Loc.y)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Loc.z)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_Snow)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_N.x)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_N.y)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_N.z)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_PavementType)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_TexCoord.x())),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_TexCoord.y())),
			CleanZeroFloat(static_cast<GLfloat>((vert.m_Altitude - fMinHeight) / altRange)),
			CleanZeroFloat((vert.m_Vegetation & 0x80)
				? (-(static_cast<GLfloat>(vert.m_Vegetation & 0x7F) / 100.f) - 1.f)
				: (static_cast<GLfloat>(vert.m_Vegetation) / 100.f)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_PavementCover)),
			CleanZeroFloat(static_cast<GLfloat>(vert.m_CityPresence)),
			legacyRoadPaint ? CleanZeroFloat(roadPaint.x()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadPaint.y()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadPaint.z()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadPaint.w()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadPaint2.x()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadPaint2.y()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadPaint2.z()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadPaint2.w()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadJunction.x()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadJunction.y()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadJunction.z()) : 0.f,
			legacyRoadPaint ? CleanZeroFloat(roadJunction.w()) : 0.f
		}};
		auto it = seen.find(key);
		if(it != seen.end())
			return it->second;

		const GLuint idx = static_cast<GLuint>(m_PreparedVerts.size() / floatStride);
		seen.emplace(key, idx);
		for(int c = 0; c < floatStride; ++c)
			m_PreparedVerts.append(key.v[c]);

		const double x = key.v[0], y = key.v[1], z = key.v[2];
		if(!m_PreparedBoundsValid)
		{
			m_PreparedBoundsMin = AuPoint(x, y, z);
			m_PreparedBoundsMax = m_PreparedBoundsMin;
			m_PreparedBoundsValid = true;
		}
		else
		{
			if(x < m_PreparedBoundsMin.x) m_PreparedBoundsMin.x = x;
			if(y < m_PreparedBoundsMin.y) m_PreparedBoundsMin.y = y;
			if(z < m_PreparedBoundsMin.z) m_PreparedBoundsMin.z = z;
			if(x > m_PreparedBoundsMax.x) m_PreparedBoundsMax.x = x;
			if(y > m_PreparedBoundsMax.y) m_PreparedBoundsMax.y = y;
			if(z > m_PreparedBoundsMax.z) m_PreparedBoundsMax.z = z;
		}
		return idx;
	};

	for(QList<AuGlobeTriAltVegNPave>::const_iterator vi = m_GlobeTris.cbegin(); vi != m_GlobeTris.cend(); ++vi)
	{
		m_PreparedIndices.append(addVert((*vi).m_Vert0, (*vi).m_RoadPaint[0], (*vi).m_RoadPaint2[0], (*vi).m_RoadJunction[0]));
		m_PreparedIndices.append(addVert((*vi).m_Vert1, (*vi).m_RoadPaint[1], (*vi).m_RoadPaint2[1], (*vi).m_RoadJunction[1]));
		m_PreparedIndices.append(addVert((*vi).m_Vert2, (*vi).m_RoadPaint[2], (*vi).m_RoadPaint2[2], (*vi).m_RoadJunction[2]));
	}

	m_GlobeTris.clear();
}

// Returns the VAO of this globe.
// Creates the model from the cache data and sets m_VAO to the result.
// Returns m_VAO, which may be 0 if it's not ready yet.
// NOTE: A gl context must be current when this function is called.
AuGLTriVAO AuGlobeModelTri::VAO(AuOpenGLFunctions& GLf)
{
	if(!IsDoneRunning())
		return AuGLTriVAO();

	if(!m_VAO.VAO() && !m_PreparedIndices.isEmpty())
	{
		const int floatStride = m_PreparedLegacyRoadPaint ? 26 : 14;
		const GLuint vertices = static_cast<GLuint>(m_PreparedVerts.size() / floatStride);
		const GLsizei byteStride = static_cast<GLsizei>(floatStride * sizeof(GLfloat));
		m_VAO.CreateGL(GLf, vertices, m_PreparedLegacyRoadPaint ? 7 : 4);
		if(m_PreparedBoundsValid)
			m_VAO.SetBounds(m_PreparedBoundsMin, m_PreparedBoundsMax);

		m_VAO.SelectGLNoTime();

		GLf.glBindBuffer(GL_ARRAY_BUFFER, m_VAO.Buffer(0));
		GLf.glBufferData(GL_ARRAY_BUFFER, m_PreparedVerts.size() * sizeof(GLfloat), m_PreparedVerts.constData(), GL_STATIC_DRAW);
		GLf.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, byteStride, 0);
		GLf.glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, byteStride, reinterpret_cast<const void*>(4 * sizeof(GLfloat)));
		GLf.glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, byteStride, reinterpret_cast<const void*>(8 * sizeof(GLfloat)));
		GLf.glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, byteStride, reinterpret_cast<const void*>(12 * sizeof(GLfloat)));
		if(m_PreparedLegacyRoadPaint)
		{
			GLf.glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, byteStride, reinterpret_cast<const void*>(14 * sizeof(GLfloat)));
			GLf.glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, byteStride, reinterpret_cast<const void*>(18 * sizeof(GLfloat)));
			GLf.glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, byteStride, reinterpret_cast<const void*>(22 * sizeof(GLfloat)));
		}

		GLf.glBindBuffer(GL_ARRAY_BUFFER, 0);
		m_VAO.DeselectGL();

		m_VAO.SetIndices(m_PreparedIndices);

		m_PreparedVerts.clear();
		m_PreparedIndices.clear();
	}

	return m_VAO;
}

// This guy does the grunt work to create the model of the globe.
void AuGlobeModelTri::run()
{
	//qDebug() << "AuGlobeModelTri::run" << m_WorldId << m_TriIndex
		//<< "maxThreads" << QThreadPool::globalInstance()->maxThreadCount();
	if(!RunStart())
	{
		//qDebug() << "AuGlobeModelTri::run" << m_WorldId << m_TriIndex << m_Killed << "never got started";
		return;
	}
	Q_ASSERT(m_GlobeTris.isEmpty());

	/*
	// Try loading from cache.
	QDir cacheDir(g_Au.CacheGame());
	QString cacheFileName = cacheDir.absoluteFilePath(QString("G%1").arg(m_WorldId.GetID()));
	QFile cacheFile(cacheFileName);
	if(CacheEnabled() && cacheFile.open(QIODevice::ReadOnly))
	{
		// Load from cache file.
		QDataStream dsfile(&cacheFile);
		dsfile.setVersion(QDataStream::Qt_4_1);

		// Read the header from the file.
		quint8 fileType;
		quint8 fileVersion;
		QDateTime storeTime;		// Date/time the cache file was created.
		dsfile >> fileType;
		dsfile >> fileVersion;
		dsfile >> storeTime;
		storeTime.setTimeSpec(Qt::UTC);
		if(fileType == GLOBE_MODEL_CACHE && fileVersion == GLOBE_MODEL_VER && storeTime >= m_WorldModifyTime)
		{
			// Cache file looks good.
			// Read the compressed byte array from the file.
			QByteArray bcomp;
			dsfile >> bcomp;

			if(!bcomp.isEmpty())
			{
				// Uncompress the byte array.
				QByteArray ba = AuUncompress(bcomp, __FILE__, __LINE__,cacheFileName);

				// Read the model cache from the uncompressed byte array.
				QDataStream ds(&ba, QIODevice::ReadOnly);
				ds.setVersion(QDataStream::Qt_4_1);
				ds >> m_GlobeTris;
				ds >> m_MaxAltMSL;
				ds >> m_MinAltMSL;
			}
		}

		// Close the file.
		cacheFile.close();
	}

	if(m_GlobeTris.isEmpty())
	*/
	{
		// Create the models since they were not loaded from the cache.
		AuEther tempEther("AuGlobeModelTri::run");
		DaWorldLL* clonedWorld = 0;
		const AuEther& etherium = g_Au.LockEtheriumDelete();
		const DaWorldLL* world = dynamic_cast<const DaWorldLL*>(etherium.FindNormalAtom(m_WorldId));
		if(world)
			clonedWorld = CloneTerrainWorldSnapshot(*world, tempEther);
		g_Au.UnlockEtheriumDelete();
		if(clonedWorld)
		{
			clonedWorld->CreateAtTerrainTriangles(m_GlobeTris, m_TerrainTri, m_Killed);
			if(g_Au.IsLegacyGeneration() && !m_Killed)
			{
				DaAtomList cities; clonedWorld->ListNormalSubatoms(cities);
				DaLegacyCity::AddRoadPaint(*clonedWorld, cities, m_GlobeTris);
			}
			if(!m_Killed && !m_GlobeTris.isEmpty())
				PrepareIndexedTriMesh(g_Au.IsLegacyGeneration());
		}

		// Store result in cache.
		/*
		if(CacheEnabled() && !m_GlobeTris.isEmpty())
		{
			// Insure the cache folder exists.
			if(g_Au.CreateCacheGame())
			{
				// The cache folder exists.
				if(cacheFile.open(QFile::WriteOnly))
				{
					// Prepare to write to the file.
					QDataStream dsfile(&cacheFile);
					dsfile.setVersion(QDataStream::Qt_4_1);

					// Write a header to the file.
					const quint8 fileType = GLOBE_MODEL_CACHE;
					const quint8 fileVersion = GLOBE_MODEL_VER;
					dsfile << fileType;
					dsfile << fileVersion;
					dsfile << m_WorldModifyTime;

					// Store model cache into a byte array so it can be compressed.
					QByteArray ba;
					QDataStream ds(&ba, QIODevice::WriteOnly);
					ds.setVersion(QDataStream::Qt_4_1);
					ds << m_GlobeTris;
					ds << m_MaxAltMSL;
					ds << m_MinAltMSL;

					// Compress the byte array.
					QByteArray bcomp = qCompress(ba);

					// Write the compressed byte array to the file.
					dsfile << bcomp;

					// Close the file.
					cacheFile.close();
				}
			}
		}
		*/
	}
	RunFinish();
	//qDebug() << "AuGlobeModelTri::run" << m_WorldId << m_TriIndex << m_Killed;
		//<< "maxThreads" << QThreadPool::globalInstance()->maxThreadCount()
		//<< "done";
}

void AuGlobeModelTri::DeleteGL()
{
	if(m_VAO.VAO())
		m_VAO.DeleteGL();
	m_PreparedVerts.clear();
	m_PreparedIndices.clear();
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuGrassImages::AuGrassImages(const DePlanetFlora* flora, int resourceZones, quint32 genSeed, const AuTime& floraChange)
{
	for(int zone = 0; zone < resourceZones; ++zone) m_Flora.append(flora[zone]);
	m_GenSeed = genSeed;
	m_FloraChange = floraChange;
}

bool AuGrassImages::GrassImage(QImage& grass)
{
	if(!IsDoneRunning())
		return false;
	grass = m_Grass;
	return !grass.isNull();
}

// This function does the grunt work.
void AuGrassImages::run()
{
	//qDebug() << "AuGrassImages::run" << m_WorldId;
	if(!RunStart())
		return;
	DePlanetFlora::PaintGroundTexture(m_Grass, m_Flora.data(), m_Flora.size(), m_GenSeed, m_FloraChange);
	RunFinish();
	//qDebug() << "AuGrassImages::run" << m_WorldId << "done.";
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuFloraImage::AuFloraImage(const DePlanetFlora& flora, quint32 genSeed, int resourceZone, const AuTime& floraChange)
{
	m_Flora = flora;
	m_GenSeed = genSeed;
	m_ResourceZone = resourceZone;
	m_FloraChange = floraChange;
}

void AuFloraImage::FloraImage(DePlanetFlora& flora, QImage& imgFlora)
{
	if(!IsDoneRunning())
		return;
	flora = m_Flora;
	imgFlora = m_FloraImage;
}

// This function does the grunt work.
void AuFloraImage::run()
{
	//qDebug() << "AuFloraImage::run" << m_WorldId;
	if(!RunStart())
		return;
	m_Flora.PaintFlora(m_FloraImage, m_GenSeed, m_ResourceZone, m_FloraChange);
	RunFinish();
	//qDebug() << "AuFloraImage::run" << m_WorldId << "done.";
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuFloraModel::AuFloraModel(const AuId& worldId, const AuPoint& groundLoc)
{
	m_GroundLoc = groundLoc;
	m_WorldId = worldId;
}

// Returns the VAO of this globe.
// Creates the model from the cache data and sets m_VAO to the result.
// Returns m_VAO, which may be 0 if it's not ready yet.
// NOTE: A gl context must be current when this function is called.
bool AuFloraModel::Flora(QMap<AuResKey, AuGlobeFlora>& grass, QMap<AuResKey, AuGlobeFlora>& shrubs,
		QMap<AuResKey, AuGlobeTree>& trees, QMap<AuResKey, AuGlobeFlora>& aquaticgrass, QMap<AuResKey, AuGlobeFlora>& aquaticshrubs)
{
	if(!IsDoneRunning())
		return false;

	grass = m_Grass;
	aquaticgrass = m_AquaticGrass;

	QMap<AuResKey, AuGlobeFlora> shrubFade(shrubs);
	shrubs = m_Shrubs;
	for(QMap<AuResKey, AuGlobeFlora>::iterator ti = shrubs.begin(); ti != shrubs.end(); ti++)
	{
		QMap<AuResKey, AuGlobeFlora>::const_iterator fi = shrubFade.constFind(ti.key());
		if(fi != shrubFade.cend())
			(*ti).m_FadeAlpha = (*fi).m_FadeAlpha;
	}

	QMap<AuResKey, AuGlobeFlora> aquaticshrubFade(aquaticshrubs);
	aquaticshrubs = m_AquaticShrubs;
	for(QMap<AuResKey, AuGlobeFlora>::iterator ti = aquaticshrubs.begin(); ti != aquaticshrubs.end(); ti++)
	{
		QMap<AuResKey, AuGlobeFlora>::const_iterator fi = aquaticshrubFade.constFind(ti.key());
		if(fi != aquaticshrubFade.cend())
			(*ti).m_FadeAlpha = (*fi).m_FadeAlpha;
	}

	QMap<AuResKey, AuGlobeTree> treeFade(trees);
	trees = m_Trees;
	for(QMap<AuResKey, AuGlobeTree>::iterator ti = trees.begin(); ti != trees.end(); ti++)
	{
		QMap<AuResKey, AuGlobeTree>::const_iterator fi = treeFade.constFind(ti.key());
		if(fi != treeFade.cend())
			(*ti).m_FadeAlpha = (*fi).m_FadeAlpha;
	}

	return true;
}

// This guy does the grunt work to create the model of the globe.
void AuFloraModel::run()
{
	//qDebug() << "AuFloraModel::run" << m_WorldId;
	if(!RunStart())
		return;
	Q_ASSERT(m_AquaticGrass.isEmpty());
	Q_ASSERT(m_AquaticShrubs.isEmpty());
	Q_ASSERT(m_Grass.isEmpty());
	Q_ASSERT(m_Shrubs.isEmpty());
	Q_ASSERT(m_Trees.isEmpty());

	// Create the models since they were not loaded from the cache.
	AuEther tempEther("AuFloraModel::run");
	DaWorldLL* clonedWorld = 0;
	quint32 genSeed = 0;
	int floraGlow = 0;
	const AuEther& etherium = g_Au.LockEtheriumDelete();
	const DaWorldLL* world = dynamic_cast<const DaWorldLL*>(etherium.FindNormalAtom(m_WorldId));
	if(world)
	{
		// Must be sure natural resources data is up-to-date on the world before we clone it.
		for(int rz=0; rz<world->ResourceZones(); rz++)
		{
			AuZoneResource res;
			world->QueryNaturalResources(res, rz);
		}

		clonedWorld = CloneTerrainWorldSnapshot(*world, tempEther);
		genSeed = world->GenSeed();
		floraGlow = world->FloraGlow();
	}
	g_Au.UnlockEtheriumDelete();
	if(clonedWorld && gp_AuGlobal)
		clonedWorld->CreateFlora(m_Grass, m_Shrubs, m_Trees, m_AquaticGrass, m_AquaticShrubs, m_GroundLoc, genSeed, floraGlow);

	RunFinish();
	//qDebug() << "AuFloraModel::run" << m_WorldId << "done.";
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuWeatherData::AuWeatherData(const AuId& worldId, const AuWeather& wx)
{
	m_WorldId = worldId;
	m_Wx = wx;
}

bool AuWeatherData::Weather(AuWeather& wx)
{
	if(!IsDoneRunning())
		return false;

	wx = m_Wx;
	return true;
}

// This guy does the grunt work to create the model of the globe.
void AuWeatherData::run()
{
	//qDebug() << "AuWeatherData::run" << m_WorldId;
	if(!RunStart())
		return;

	// Create the models since they were not loaded from the cache.
	DaWorldLL* clonedWorld = 0;
	quint32 genSeed = 0;
	float solarOrbitRadius = 1;
	float sunLightAtten = 1;
	const AuEther& etherium = g_Au.LockEtheriumDelete();
	const DaWorldLL* world = dynamic_cast<const DaWorldLL*>(etherium.FindNormalAtom(m_WorldId));
	if(world)
	{
		clonedWorld = (DaWorldLL*)world->Clone();			// Clone the world so it can make grass without locking etherium.
		genSeed = world->GenSeed();

		const DaStar* star = world->FindParentStarInEnv();
		if(star)
		{
			if(world->IsSatellite())
				solarOrbitRadius = ((const DaWorld*)world->Parent())->OrbitRadius();
			else
				solarOrbitRadius = world->OrbitRadius();
			sunLightAtten = star->LightAttenuation(0);
		}
	}
	g_Au.UnlockEtheriumDelete();
	if(clonedWorld)
	{
		AuDice dice;
		dice.Seed(genSeed);
		DaWorldSphere* glclone = dynamic_cast<DaWorldSphere*>(clonedWorld);
		if(glclone)
			m_Wx.InitSphere(*glclone, glclone->Radius100km(), dice, solarOrbitRadius, sunLightAtten);
		else
		{
			DaWorldRingSection* rsclone = dynamic_cast<DaWorldRingSection*>(clonedWorld);
			if(rsclone)
				m_Wx.InitRingSection(*rsclone, dice, solarOrbitRadius, sunLightAtten);
		}
		delete clonedWorld;
	}
	RunFinish();
	//qDebug() << "AuWeatherData::run" << m_WorldId << "done.";
}

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuRockModel::AuRockModel(const AuId& worldId, const AuPoint& groundLoc)
{
	m_GroundLoc = groundLoc;
	m_WorldId = worldId;
}

// Returns the VAO of this globe.
// Creates the model from the cache data and sets m_VAO to the result.
// Returns m_VAO, which may be 0 if it's not ready yet.
// NOTE: A gl context must be current when this function is called.
bool AuRockModel::Rock(QMap<AuResKey, AuGlobeRock>& rocks)
{
	if(!IsDoneRunning())
		return false;

	//rocks = m_Rock;

	QMap<AuResKey, AuGlobeRock> rockFade(rocks);
	rocks = m_Rock;
	for(QMap<AuResKey, AuGlobeRock>::iterator ri = rocks.begin(); ri != rocks.end(); ri++)
	{
		QMap<AuResKey, AuGlobeRock>::const_iterator fi = rockFade.constFind(ri.key());
		if(fi != rockFade.cend())
			(*ri).m_FadeAlpha = (*fi).m_FadeAlpha;
	}

	return true;
}

// This guy does the grunt work to create the model of the globe.
void AuRockModel::run()
{
	//qDebug() << "AuRockModel::run" << m_WorldId;
	if(!RunStart())
		return;
	Q_ASSERT(m_Rock.isEmpty());

	// Create the models since they were not loaded from the cache.
	AuEther tempEther("AuRockModel::run");
	DaWorldLL* clonedWorld = 0;
	quint32 genSeed = 0;
	const AuEther& etherium = g_Au.LockEtheriumDelete();
	const DaWorldLL* world = dynamic_cast<const DaWorldLL*>(etherium.FindNormalAtom(m_WorldId));
	if(world)
	{
		// Must be sure natural resources data is up-to-date on the world before we clone it.
		for(int rz=0; rz<world->ResourceZones(); rz++)
		{
			AuZoneResource res;
			world->QueryNaturalResources(res, rz);
		}

		clonedWorld = CloneTerrainWorldSnapshot(*world, tempEther);
		genSeed = world->GenSeed();
	}
	g_Au.UnlockEtheriumDelete();
	if(clonedWorld)
	{
		clonedWorld->CreateRocks(m_Rock, m_GroundLoc, genSeed, g_Au.RockViewRangeFt() + 100*FeetPerMeter(), true);
		// Clear built legacy footprints from visual rocks on all world types.
		// Resource queries never consume this distribution.
		DaAtomList subs;
		clonedWorld->ListNormalSubatoms(subs);
		for(const DaAtom* atom : subs)
			if(const auto* city = dynamic_cast<const DaLegacyCity*>(atom))
				city->RemoveInteriorRocks(*clonedWorld, m_Rock);
	}

	RunFinish();
	//qDebug() << "AuRockModel::run" << m_WorldId << "done.";
}

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

