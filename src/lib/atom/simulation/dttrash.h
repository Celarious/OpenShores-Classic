//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: dttrash.h,v 1.4 2022/02/19 17:38:41 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#ifndef DtTrash_H
#define DtTrash_H

#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QWaitCondition>

class DaAtom;

class DtTrash : public QThread
{
	Q_OBJECT;
public:
	DtTrash(QObject* parent=0);
	~DtTrash();

	inline bool Alive() const
	{
		QMutexLocker locker(&m_Mutex);
		return m_Alive;
	}

	inline void Kill()
	{
		QMutexLocker locker(&m_Mutex);
		m_Alive = false;
		m_Wake.wakeAll();
	}

protected:
	virtual void run();

private:
	mutable QMutex	m_Mutex;
	QWaitCondition	m_Wake;
	bool			m_Alive;			// Used to know when I'm supposed to die.
};

#endif // DtTrash_H
