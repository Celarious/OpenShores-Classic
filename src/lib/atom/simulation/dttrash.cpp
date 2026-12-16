//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: dttrash.cpp,v 1.32 2022/02/19 17:46:39 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "dttrash.h"
//
#include "auglobal.h"
#include "autime.h"
#include "daatom.h"
#include "dasector.h"
#include "dasolarsystem.h"
#include "dauniverse.h"

DtTrash::DtTrash(QObject* parent) : QThread(parent), m_Alive(true)
{
}

DtTrash::~DtTrash()
{
}

void DtTrash::run()
{
	while(Alive())
	{
		// Calculate a sleep time before deleting another atom, based on the number of atoms left to delete.
		size_t trashAtoms = g_Au.DeleteEtheriumTrashAtom();
		unsigned long sleepMs = (trashAtoms < 10000)
			? (10000 / ((unsigned long)trashAtoms + 1))	// Distribute the deletions over a 10 second period.
			: 1;										// Minimal yield when we have lots of work to do.
		QMutexLocker locker(&m_Mutex);
		if(!m_Alive)
			break;
		m_Wake.wait(&m_Mutex, sleepMs);
	}
}
