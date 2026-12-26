//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: dtlogindb.cpp,v 1.87 2022/04/08 16:09:11 build Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "dtlogindb.h"
//
#include "audef.h"
#include "augear.h"
#include "auglobal.h"
#include "auloginserverapp.h"
#include "aupasshash.h"
#include "auplayerrec.h"
#include "aucontactrec.h"
#include "auutil.h"
#include "dhdna.h"
#include <QCryptographicHash>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

DtLoginDb::DtLoginDb(QObject* parent) : QThread(parent), m_semAlive(1)
{
	m_semAlive.acquire(1);	// I live...
}

DtLoginDb::~DtLoginDb()
{
	//qDebug("DtLoginDb terminated.");
}

bool DtLoginDb::OpenDatabase(QSqlDatabase& db)
{
	const QString dbPass = AuUtil::DatabasePassword();
	if(dbPass.isEmpty())
	{
		qWarning("AU_DB_PASSWORD is not set; refusing to open auLogin database.");
		return false;
	}
	db.setDatabaseName("auLogin");			// NOTE: Name is case sensitive.
	db.setHostName(qEnvironmentVariable("AU_LOGIN_DB_HOST", "LoginDb.Hazeron.net"));
	if(!db.open("audog", dbPass))
	{
		QSqlError er = db.lastError();
		QString sdv = er.driverText();
		QString sdb = er.databaseText();
		qWarning("Failed to open database connection:\n%s\n%s\n",
			(const char *)sdv.toLatin1(),
			(const char *)sdb.toLatin1());
		return false;
	}
	//qDebug("DtLoginDb::OpenDatabase - ok");
	return true;
}

bool DtLoginDb::OpenUniverseDatabase(QSqlDatabase& db)
{
	const QString dbPass = AuUtil::DatabasePassword();
	if(dbPass.isEmpty())
	{
		qWarning("AU_DB_PASSWORD is not set; refusing to open auUniverse database.");
		return false;
	}
	db.setDatabaseName("auUniverse");			// NOTE: Name is case sensitive.
	db.setHostName(qEnvironmentVariable("AU_UNIVERSE_DB_HOST", "UniverseDb.Hazeron.net"));
	if(!db.open("audog", dbPass))
	{
		QSqlError er = db.lastError();
		QString sdv = er.driverText();
		QString sdb = er.databaseText();
		qWarning("Failed to open database connection:\n%s\n%s\n",
			(const char *)sdv.toLatin1(),
			(const char *)sdb.toLatin1());
		return false;
	}

	if(g_Au.m_CommodityArray.empty())
		g_Au.m_CommodityArray.Load();
	return true;
}

void DtLoginDb::run()
{
	//qDebug("DtLoginDb started.");
	QSqlDatabase db = QSqlDatabase::addDatabase("QPSQL7", "AuLogin");
	QSqlDatabase udb = QSqlDatabase::addDatabase("QPSQL7", "AuUniverse");
	while(Alive())
	{
		// Check for db updates that are queued for my attention.
		if(auLoginServerApp->HasQueuedOperations())
			PerformQueuedOperations();

		// Decay the login cache items.
		DecayLoginCache();

		if(!auLoginServerApp->HasQueuedOperations())
		{
			auLoginServerApp->m_LoginMutex.lock();
			auLoginServerApp->m_LoginWorkCond.wait(&auLoginServerApp->m_LoginMutex, 100);
			auLoginServerApp->m_LoginMutex.unlock();
		}
	}

	// Remove the database.
	QSqlDatabase::removeDatabase("AuLogin");
	QSqlDatabase::removeDatabase("AuUniverse");
}

void DtLoginDb::PerformQueuedOperations()
{
	//qDebug("DtLoginDb::PerformQueuedOperations");
	QSqlDatabase db = QSqlDatabase::database("AuLogin", false);
	if(!OpenDatabase(db))
		return;

	// Universe database is only opened when needed.
	QSqlDatabase udb = QSqlDatabase::database("AuUniverse", false);

	// Snapshot PBKDF2-heavy queues under lock so slow password hashing runs without holding m_LoginMutex.
	QVector<AuNewPlayer> pendingNewPlayers;
	QVector<AuSetEmail> localSetEmail;
	QVector<AuSetPassword> localSetPassword;
	QVector<AuResetPassword> pendingResetPassword;
	QVector<AuLoginAttempt> pendingLoginAttempts;

	auLoginServerApp->m_LoginMutex.lock();
	for(QVector<AuNewPlayer>::const_iterator it = auLoginServerApp->m_NewPlayers.constBegin();
			it != auLoginServerApp->m_NewPlayers.constEnd(); ++it)
	{
		if(!(*it).IsResolved())
			pendingNewPlayers.append(*it);
	}
	localSetEmail.swap(auLoginServerApp->m_SetEmail);
	localSetPassword.swap(auLoginServerApp->m_SetPassword);
	for(QVector<AuResetPassword>::const_iterator it = auLoginServerApp->m_ResetPassword.constBegin();
			it != auLoginServerApp->m_ResetPassword.constEnd(); ++it)
	{
		if(!(*it).IsResolved())
			pendingResetPassword.append(*it);
	}
	for(QVector<AuLoginAttempt>::const_iterator it = auLoginServerApp->m_LoginAttempts.constBegin();
			it != auLoginServerApp->m_LoginAttempts.constEnd(); ++it)
	{
		if(!(*it).IsResolved())
			pendingLoginAttempts.append(*it);
	}
	auLoginServerApp->m_LoginMutex.unlock();

	// New player create requests (runs PBKDF2 outside m_LoginMutex).
	if(!pendingNewPlayers.isEmpty())
	{
		for(QVector<AuNewPlayer>::iterator it = pendingNewPlayers.begin();
				it != pendingNewPlayers.end(); ++it)
		{
			// Validate data
			if((*it).m_Name.isEmpty() || (*it).m_Name.length() > 64 || (*it).m_Name.trimmed() != (*it).m_Name)
			{
				(*it).m_Result = AuNewPlayer::BadBlankName;
				continue;
			}
			else if((*it).m_PassCrypt.size() != 20)
			{
				(*it).m_Result = AuNewPlayer::BadBlankPassword;
				continue;
			}
			else if((*it).m_Email.isEmpty())
			{
				(*it).m_Result = AuNewPlayer::BadBlankEmail;
				continue;
			}
			else if(!AuUtil::IsValidEmailAddress((*it).m_Email))
			{
				(*it).m_Result = AuNewPlayer::BadEmail;
				continue;
			}

			// Check for existing player with same name pending add.
			for(QVector<AuNewPlayer>::const_iterator ic = pendingNewPlayers.constBegin();
					ic != pendingNewPlayers.constEnd(); ++ic)
			{
				if((*ic).m_Name == (*it).m_Name)
				{
					if(it - pendingNewPlayers.begin() == ic - pendingNewPlayers.constBegin())
						continue;
					(*it).m_Result = AuNewPlayer::BadAccountExistsPending;
					break;
				}
			}
			if((*it).IsResolved())
				continue;

			// Query database for existing player record with the same name.
			AuPlayerRec exPlayer;
			if(exPlayer.Select((*it).m_Name))
			{
				(*it).m_Result = AuNewPlayer::BadAccountExists;
				continue;
			}

			// Attempt to add the new account to the user database.
			AuPlayerRec player((*it).m_Name, (*it).m_PassCrypt, (*it).m_Email, (*it).m_AccountType);
			int result = player.Create(db);
			if(result == 0)
			{
				(*it).m_Result = AuNewPlayer::Success;
				(*it).m_AcctId = player.Id();
			}
			else if(result == 2)
			{
				(*it).m_Result = AuNewPlayer::BadAccountExists;
			}
			else if(result != 1)
			{
				(*it).m_Result = AuNewPlayer::BadDbErr;
				QSqlError er = db.lastError();
				QString sdv = er.driverText();
				QString sdb = er.databaseText();
				qWarning() << "error: PerformQueuedOperations" << sdv << sdb << "Failed to exec database query.";
			}
		}

		auLoginServerApp->m_LoginMutex.lock();
		for(QVector<AuNewPlayer>::const_iterator res = pendingNewPlayers.constBegin();
				res != pendingNewPlayers.constEnd(); ++res)
		{
			for(QVector<AuNewPlayer>::iterator dst = auLoginServerApp->m_NewPlayers.begin();
					dst != auLoginServerApp->m_NewPlayers.end(); ++dst)
			{
				if(!(*dst).IsResolved() && (*dst).m_ServerId == (*res).m_ServerId)
				{
					(*dst).m_Result = (*res).m_Result;
					(*dst).m_AcctId = (*res).m_AcctId;
					break;
				}
			}
		}
		auLoginServerApp->m_LoginMutex.unlock();
		auLoginServerApp->m_LoginResultCond.wakeAll();
	}

	// Player email address changes (runs PBKDF2 outside m_LoginMutex).
	for(QVector<AuSetEmail>::iterator it = localSetEmail.begin(); it != localSetEmail.end(); ++it)
	{
		if(!AuUtil::IsValidEmailAddress((*it).m_Email))
			continue;

		AuPlayerRec player;
		if(player.Select((*it).m_Name, (*it).m_PassCrypt) && player.Email() != (*it).m_Email)
		{
			QString sq;
			QSqlQuery ql(QString(), db);
			sq = QObject::tr("UPDATE g_Player SET email=? WHERE id=%1;").arg(player.Id());
			ql.prepare(sq);
			ql.addBindValue((*it).m_Email);
			if(!ql.exec())
				qWarning("ERROR! PerformQueuedOperations - Player %d Email %s UPDATE FAILED.",
						player.Id(), (const char*)(*it).m_Email.toLatin1());
		}
	}

	// Player password changes (runs PBKDF2 outside m_LoginMutex).
	for(QVector<AuSetPassword>::iterator it = localSetPassword.begin();
			it != localSetPassword.end(); ++it)
	{
		if((*it).m_NewPassCrypt.size() != 20)
			continue;

		AuPlayerRec player;
		if(player.Select((*it).m_Name, (*it).m_PassCrypt) && player.PassCrypt() != (*it).m_NewPassCrypt)
		{
			const QByteArray protectedHash = AuPassHash::Protect((*it).m_NewPassCrypt);
			if(protectedHash.isEmpty())
				continue;

			QString sq;
			QSqlQuery ql(QString(), db);
			sq = QObject::tr("UPDATE g_Player SET passcrypt=? WHERE id=%1;").arg(player.Id());
			ql.prepare(sq);
			ql.addBindValue(protectedHash);
			if(!ql.exec())
				qWarning() << "ERROR! PerformQueuedOperations - Player" << player.Id() << "password UPDATE FAILED.";

			// The player record must be flushed from the login cache due to this change.
			DeleteLoginCacheItem(player.Id());
		}
	}

	// Authenticated password reset lookup/apply requests (runs PBKDF2 outside m_LoginMutex).
	if(!pendingResetPassword.isEmpty())
	{
		for(QVector<AuResetPassword>::iterator it = pendingResetPassword.begin();
				it != pendingResetPassword.end(); ++it)
		{
			AuPlayerRec player;
			if(!player.Select((*it).m_Name) || !player.Id() ||
					player.AccountType() == ACCT_Server || player.AccountType() == ACCT_LockedOut)
			{
				(*it).m_Result = AuResetPassword::NotFound;
				continue;
			}

			if((*it).m_Op == AuResetPassword::OpLookup)
			{
				if(!AuUtil::IsValidEmailAddress(player.Email()))
				{
					(*it).m_Result = AuResetPassword::NotFound;
					continue;
				}
				(*it).m_ResolvedName = player.LoginName();
				(*it).m_ResolvedEmail = player.Email();
				(*it).m_Result = AuResetPassword::Success;
			}
			else if((*it).m_Op == AuResetPassword::OpApply)
			{
				if((*it).m_NewPassCrypt.size() != 20)
				{
					(*it).m_Result = AuResetPassword::DbError;
					continue;
				}
				const QByteArray protectedHash = AuPassHash::Protect((*it).m_NewPassCrypt);
				if(protectedHash.isEmpty())
				{
					(*it).m_Result = AuResetPassword::DbError;
					continue;
				}

				QSqlQuery ql(QString(), db);
				ql.prepare(QString("UPDATE g_Player SET passcrypt=? WHERE id=%1;").arg(player.Id()));
				ql.addBindValue(protectedHash);
				if(!ql.exec())
				{
					qWarning() << "ERROR! PerformQueuedOperations - Player" << player.Id() << "password reset UPDATE FAILED.";
					(*it).m_Result = AuResetPassword::DbError;
					continue;
				}

				DeleteLoginCacheItem(player.Id());
				(*it).m_ResolvedName = player.LoginName();
				(*it).m_Result = AuResetPassword::Success;
			}
			else
			{
				(*it).m_Result = AuResetPassword::NotFound;
			}
		}

		auLoginServerApp->m_LoginMutex.lock();
		for(QVector<AuResetPassword>::const_iterator done = pendingResetPassword.constBegin();
				done != pendingResetPassword.constEnd(); ++done)
		{
			for(QVector<AuResetPassword>::iterator live = auLoginServerApp->m_ResetPassword.begin();
					live != auLoginServerApp->m_ResetPassword.end(); ++live)
			{
				if(!(*live).IsResolved() && (*live).m_ServerId == (*done).m_ServerId &&
						(*live).m_Op == (*done).m_Op && (*live).m_Name == (*done).m_Name)
				{
					(*live).m_Result = (*done).m_Result;
					(*live).m_ResolvedName = (*done).m_ResolvedName;
					(*live).m_ResolvedEmail = (*done).m_ResolvedEmail;
					break;
				}
			}
		}
		auLoginServerApp->m_LoginMutex.unlock();
		auLoginServerApp->m_LoginResultCond.wakeAll();
	}

	// Resolve player login attempts (runs PBKDF2 and universe avatar lookup outside m_LoginMutex).
	if(!pendingLoginAttempts.isEmpty())
	{
		for(QVector<AuLoginAttempt>::iterator it = pendingLoginAttempts.begin();
				it != pendingLoginAttempts.end(); ++it)
		{
			// Attempt to load the player account record.
			AuPlayerRec player;
			CheckLoginCache((*it).m_Name, (*it).m_PassCrypt, (*it).m_ClientName, player);	// Try to load it from the cache.
			if(!player.Id())
				player.Select((*it).m_Name, (*it).m_PassCrypt);	// Load from db.

			if(!player.Id())
			{
				// Failed to select player record or the account is disabled.
				(*it).m_Result = AuLoginAttempt::Failure;
			}
			else if(player.AccountType() == ACCT_LockedOut)
			{
				(*it).m_Result = AuLoginAttempt::LockedOut;
			}
			else if((*it).m_TestCredentialsOnly)
			{
				(*it).m_Result = AuLoginAttempt::Success;
				(*it).m_PlayerId = player.Id();

#if defined(Free2Play)
				ACCOUNT status;
				if(player.AccountType() == ACCT_Expired)
					status = ACCT_Active;
				else
					status = player.AccountType();
				QString sq;
				QSqlQuery ql(QString(), db);
				sq = QString("UPDATE g_Player SET status=%2, activated=?, days=30 WHERE id=%1;")
					.arg(player.Id())
					.arg(status);
				ql.prepare(sq);
				ql.addBindValue(QDateTime::currentDateTimeUtc());
				ql.exec();
#endif
			}
			else
			{
				const QByteArray rawSessionToken = player.InitConfirmation();

				QString sq;
				QSqlQuery ql(QString(), db);
#if defined(Free2Play)
				ACCOUNT status;
				if(player.AccountType() == ACCT_Expired)
					status = ACCT_Active;
				else
					status = player.AccountType();
				sq = QString("UPDATE g_Player SET status=%2, isLoggedIn='y', confirm=?, session_token=?, activated=?, days=30 WHERE id=%1;")
					.arg(player.Id())
					.arg(status);
				ql.prepare(sq);
				ql.addBindValue(player.ConfirmationNumber());
				ql.addBindValue(player.SessionTokenHash());
				ql.addBindValue(QDateTime::currentDateTimeUtc());
#else
				sq = QString("UPDATE g_Player SET isLoggedIn='y', confirm=?, session_token=? WHERE id=%1;").arg(player.Id());
				ql.prepare(sq);
				ql.addBindValue(player.ConfirmationNumber());
				ql.addBindValue(player.SessionTokenHash());
#endif
				if(ql.exec())
				{
					(*it).m_Result = AuLoginAttempt::Success;
					player.SetLoggedIn(true);

					(*it).m_AccountExpiry = player.AccountExpiry();
					(*it).m_AccountType = player.AccountType();
					(*it).m_ConfirmNum = player.ConfirmationNumber();
					(*it).m_SessionToken = rawSessionToken;
					(*it).m_PlayerId = player.Id();
					for(int iu=0; iu<6; iu++)
						(*it).m_UnitId[iu] = player.AvatarId(iu);

					if(!udb.isOpen())
						OpenUniverseDatabase(udb);
					if(udb.isOpen())
					{
						for(int iu=0; iu<6; iu++)
						{
							if((*it).m_UnitId[iu].IsNull())
								continue;
							QString sq;
							QSqlQuery qu(QString(), udb);
							sq = QString("SELECT name, sex, isLefty, hair, shave, dna, dna4, inv FROM a_Person WHERE id=%1;")
								.arg((*it).m_UnitId[iu].GetID());
							qu.prepare(sq);
							if(!qu.exec())
								qWarning() << "error: DtLoginDb::PerformQueuedOperations sq" << sq << "err" << qu.lastError();
							if(qu.next())
							{
								int qv = 0;
								(*it).m_UnitName[iu] = qu.value(qv++).toString();
								(*it).m_UnitGender[iu] = (GENDER)qu.value(qv++).toInt();
								(*it).m_UnitHand[iu] = qu.value(qv++).toBool() ? LeftHanded : RightHanded;
								(*it).m_UnitHair[iu] = qu.value(qv++).toInt();
								(*it).m_UnitShave[iu] = qu.value(qv++).toInt();

								QByteArray baol = qu.value(qv++).toByteArray();
								QByteArray banu = qu.value(qv++).toByteArray();
								if(banu.isEmpty())
									(*it).m_UnitDNA[iu] = new DhDNA(baol);
								else
								{
									QDataStream in(banu);
									in.setVersion(QDataStream::Qt_5_7);
									(*it).m_UnitDNA[iu] = AuDNABase::ReadDynamic(in);
								}

								QByteArray ba = qu.value(qv++).toByteArray();
								if(!ba.isEmpty())
								{
									QDataStream in(ba);
									in.setVersion(QDataStream::Qt_4_1);
									AuGear gear;
									in >> gear;
									(*it).m_UnitArmor[iu] = gear.ArmorWorn();
									(*it).m_UnitClothes[iu] = gear.ClothingWorn();
									(*it).m_UnitHat[iu] = gear.HelmetOrHatWorn();
									const AuItem* item = gear.HelmetItemWorn();
									if(item)
										(*it).m_UnitVisor[iu] = item->State();
									else
										(*it).m_UnitVisor[iu] = 0;
								}
							}
							else
							{
								QSqlQuery qdel(QString(), db);
								QString sqdel = QString("UPDATE g_Player SET idu%2=0 WHERE id=%1;").arg(player.Id()).arg(iu+1);
								qdel.prepare(sqdel);
								qdel.exec();
								(*it).m_UnitId[iu] = AuId();
							}
						}
					}
				}
				else
				{
					(*it).m_Result = AuLoginAttempt::Failure;
				}
			}

			if(player.Id())
				CacheLoginAttempt((*it).m_ClientName, player);
		}

		auLoginServerApp->m_LoginMutex.lock();
		for(QVector<AuLoginAttempt>::const_iterator res = pendingLoginAttempts.constBegin();
				res != pendingLoginAttempts.constEnd(); ++res)
		{
			for(QVector<AuLoginAttempt>::iterator dst = auLoginServerApp->m_LoginAttempts.begin();
					dst != auLoginServerApp->m_LoginAttempts.end(); ++dst)
			{
				if(!(*dst).IsResolved() && (*dst).m_ServerId == (*res).m_ServerId)
				{
					*dst = *res;
					break;
				}
			}
		}
		auLoginServerApp->m_LoginMutex.unlock();
		auLoginServerApp->m_LoginResultCond.wakeAll();
	}

	auLoginServerApp->m_LoginMutex.lock();

	// Player unit assignment.
	if(!auLoginServerApp->m_SetUnit.isEmpty())
	{
		for(QVector<AuSetUnit>::iterator it = auLoginServerApp->m_SetUnit.begin(); it != auLoginServerApp->m_SetUnit.end(); it++)
		{
			if((*it).m_UnitId.IsNull())
				continue;

			AuPlayerRec player;
			if(player.Select((*it).m_PlayerId, (*it).m_ConfirmNum, (*it).m_SessionToken) &&
					player.IsLoggedIn() && player.AccountType() != ACCT_LockedOut)
			{
				// Selected the player record from the database.
				bool changedPlayerRec = false;
				if((*it).m_IsDelete)
				{
					// Find the unit id slot to delete
					int iu = player.DeleteAvatar((*it).m_UnitId);
					if(iu >= 0)
					{
						QString sq;
						QSqlQuery ql(QString(), db);
						sq = QString("UPDATE g_Player SET idu%1=0 WHERE id=%2;")
							.arg(iu+1).arg((*it).m_PlayerId);
						ql.prepare(sq);
						if(!ql.exec())
							qWarning("error: PerformQueuedOperations - Player %d delete unit %d UPDATE FAILED.",
									(*it).m_PlayerId, (*it).m_UnitId.GetID());
						else
							changedPlayerRec = true;
					}
					else
					{
						qWarning("error: PerformQueuedOperations - Player %d has no unit id %d to delete.",
								(*it).m_PlayerId, (*it).m_UnitId.GetID());
					}
				}
				else
				{
					// Reject binding an avatar ID that is already owned by another account.
					AuPlayerRec existingOwner;
					if(existingOwner.Select((*it).m_UnitId) && existingOwner.Id() != player.Id())
					{
						qWarning("ERROR! PerformQueuedOperations - Refusing to bind unit %d to player %d; already owned by player %d.",
								(*it).m_UnitId.GetID(), (*it).m_PlayerId, existingOwner.Id());
						continue;
					}

					// Find an available unit id slot; that is one with a null unit id.
					int iu = player.AddAvatar((*it).m_UnitId);
					if(iu >= 0)
					{
						QString sq;
						QSqlQuery ql(QString(), db);
						sq = QString("UPDATE g_Player SET idu%1=? WHERE id=%2;")
							.arg(iu+1).arg((*it).m_PlayerId);
						ql.prepare(sq);
						ql.addBindValue((*it).m_UnitId.GetID());
						if(!ql.exec())
							qWarning("ERROR! PerformQueuedOperations - Player %d Unit %d UPDATE FAILED.",
									(*it).m_PlayerId, (*it).m_UnitId.GetID());
						else
							changedPlayerRec = true;
					}
					else
					{
						qWarning("ERROR! PerformQueuedOperations - Player %d has no empty slots for new unit id %d.",
								(*it).m_PlayerId, (*it).m_UnitId.GetID());
					}
				}

				// The login cache must be updated immediately with this change.
				if(changedPlayerRec)
					CacheLoginAttempt((*it).m_ClientName, player);	// Update/insert cache item.
			}
		}
		auLoginServerApp->m_SetUnit.clear();
	}

	// Player units born.
	if(!auLoginServerApp->m_UnitBorn.isEmpty())
	{
		for(QVector<AuUnitBorn>::iterator it = auLoginServerApp->m_UnitBorn.begin(); it != auLoginServerApp->m_UnitBorn.end(); it++)
		{
			AuPlayerRec player;
			if(player.Select((*it).m_MotherId))
			{
				// Selected the player record from the database.
				bool changedPlayerRec = false;

				// Find an available unit id slot; that is one with a null unit id.
				// If we don't find one, the attempt to add fails quietly. That is expected. There is no guarantee of a slot when
				// a new avatar is born.
				int iu = player.AddAvatar((*it).m_UnitId);
				if(iu >= 0)
				{
					QString sq;
					QSqlQuery ql(QString(), db);
					sq = QString("UPDATE g_Player SET idu%1=? WHERE id=%2;")
						.arg(iu+1).arg(player.Id());
					ql.prepare(sq);
					ql.addBindValue((*it).m_UnitId.GetID());
					if(!ql.exec())
						qWarning("ERROR! PerformQueuedOperations - Player %d Unit born %d UPDATE FAILED.",
								player.Id(), (*it).m_UnitId.GetID());
					else
						changedPlayerRec = true;
				}

				// The login cache must be updated immediately with this change.
				if(changedPlayerRec)
					CacheLoginAttempt((*it).m_ClientName, player);	// Update/insert cache item.
			}
		}
		auLoginServerApp->m_UnitBorn.clear();
	}

	// Player units died.
	if(!auLoginServerApp->m_UnitDied.isEmpty())
	{
		for(QVector<AuUnitDied>::iterator it = auLoginServerApp->m_UnitDied.begin(); it != auLoginServerApp->m_UnitDied.end(); it++)
		{
			AuPlayerRec player;
			if(player.Select((*it).m_UnitId))
			{
				// Selected the player record from the database.
				bool changedPlayerRec = false;

				// We loaded a player record with that unit id; we should find it among their current units.
				int iu = player.DeleteAvatar((*it).m_UnitId);
				if(iu >= 0)
				{
					QString sq;
					QSqlQuery ql(QString(), db);
					sq = QString("UPDATE g_Player SET idu%1=? WHERE id=%2;")
						.arg(iu+1).arg(player.Id());
					ql.prepare(sq);
					ql.addBindValue(0);
					if(!ql.exec())
						qWarning("ERROR! PerformQueuedOperations - Player %d Unit died %d UPDATE FAILED.",
								player.Id(), (*it).m_UnitId.GetID());
					else
						changedPlayerRec = true;
				}

				// The login cache must be updated immediately with this change.
				if(changedPlayerRec)
					CacheLoginAttempt((*it).m_ClientName, player);	// Update/insert cache item.
			}
		}
		auLoginServerApp->m_UnitDied.clear();
	}

	// Player units to transfer.
	if(!auLoginServerApp->m_UnitTransfer.isEmpty())
	{
		for(QVector<AuUnitTransfer>::iterator it = auLoginServerApp->m_UnitTransfer.begin();
				it != auLoginServerApp->m_UnitTransfer.end(); it++)
		{
			AuPlayerRec playerOffering;
			AuPlayerRec playerAccepting;
			//qDebug() << "UnitTransfer" << (*it).m_AvatarId << (*it).m_AccepterId << playerOffering.Id() << playerAccepting.Id();
			if(playerOffering.Select((*it).m_AvatarId) && playerAccepting.Select((*it).m_AccepterId) &&
					playerOffering.Id() &&
					playerAccepting.Id() &&
					playerOffering.Id() != playerAccepting.Id())
			{
				// Selected the relevant player records from the database and they are not the same account.
				// Insure the accepter still has an empty slot.
				int iacc = playerAccepting.EmptyAvatarIndex();

				// Locate the avatar in the offerer's list of avatars.
				int ioff = playerOffering.AvatarIndex((*it).m_AvatarId);

				if(iacc >= 0 && ioff >= 0)
				{
					// Both accounts are ok for the transfer.
					bool changedAcceptingRec = false;
					bool changedOfferingRec = false;

					// Add the avatar to the accepter's account.
					{
						iacc = playerAccepting.AddAvatar((*it).m_AvatarId);

						QString sq;
						QSqlQuery ql(QString(), db);
						sq = QString("UPDATE g_Player SET idu%1=? WHERE id=%2;")
							.arg(iacc+1).arg(playerAccepting.Id());
						ql.prepare(sq);
						ql.addBindValue((*it).m_AvatarId.GetID());
						if(!ql.exec())
							qWarning("ERROR! PerformQueuedOperations - Player %d Unit transfer %d UPDATE FAILED.",
									playerAccepting.Id(), (*it).m_AvatarId.GetID());
						else
							changedAcceptingRec = true;
					}

					// Remove the avatar from the offerer's account.
					{
						playerOffering.DeleteAvatar((*it).m_AvatarId);

						QString sq;
						QSqlQuery ql(QString(), db);
						sq = QString("UPDATE g_Player SET idu%1=0 WHERE id=%2;")
							.arg(ioff+1).arg(playerOffering.Id());
						ql.prepare(sq);
						if(!ql.exec())
							qWarning("ERROR! PerformQueuedOperations - Player %d Unit transfer %d UPDATE FAILED.",
									playerOffering.Id(), (*it).m_AvatarId.GetID());
						else
							changedOfferingRec = true;
					}

					// The login cache must be updated immediately with this change.
					if(changedOfferingRec)
						CacheLoginAttempt((*it).m_ClientName, playerOffering);	// Update/insert cache item.
					if(changedAcceptingRec)
						CacheLoginAttempt((*it).m_ClientName, playerAccepting);	// Update/insert cache item.
				}
			}
		}
		auLoginServerApp->m_UnitTransfer.clear();
	}

#if defined(AUSTEAM)
	// Resolve steam player login attempts
	for(QVector<AuLoginSteamAttempt>::iterator it = auLoginServerApp->m_LoginSteamAttempts.begin();
			it != auLoginServerApp->m_LoginSteamAttempts.end(); it++)
	{
		if(!(*it).IsResolved())
		{
			// Generate a password from their name.
			QString password((*it).Name() + "*");

			// Put password into a byte array.
			QByteArray passBytes;
			passBytes.append(password);

			// Create a SHA-1 hash from the password.
			QCryptographicHash passHash(QCryptographicHash::Sha1);
			passHash.addData(passBytes);
			QByteArray passCrypt = passHash.result();

			// Attempt to load the player account record.
			AuPlayerRec player;
			QString name((*it).Name());
			//qDebug() << "AuLoginSteamAttempt name" << (*it).Name() << "clientName" << (*it).m_ClientName;
			CheckLoginCache(name, passCrypt, (*it).m_ClientName, player);	// Try to load it from the cache.
			if(!player.Id())
			{
				// Player record was not in the cache.
				if(!player.Select(name))	// Load from db.
				{
					// Player record was not in the database.
					// Create a new login account for the steam player.
#if defined(Free2Play)
					player = AuPlayerRec(name, passCrypt, "", ACCT_Active);
#else
					player = AuPlayerRec(name, passCrypt, "", ACCT_Trial);
#endif
					player.CreateSteam(db);
					//qDebug() << "AuLoginSteamAttempt not in db, created id" << player.Id();
				}
				//else
				//{
					//qDebug() << "AuLoginSteamAttempt already in db, existing id" << player.Id();
				//}
			}

			if(!player.Id() || player.AccountType() == ACCT_LockedOut)
			{
				// Failed to select or create player record, or account is locked out.
				(*it).m_Result = AuLoginSteamAttempt::Failure;
			}
			else if((*it).m_TestCredentialsOnly)
			{
				// Password check succeeded. We won't actually login.
				// We don't include unit id, confirmation number, or authority
				// to create empires with this result. The caller doesn't need
				// to know it.
				(*it).m_Result = AuLoginSteamAttempt::Success;
				(*it).m_PlayerId = player.Id();
			}
			else
			{
				// Password check succeeded.
				const QByteArray rawSessionToken = player.InitConfirmation();

				// Login to the database.
				QString sq;
				QSqlQuery ql(QString(), db);
				sq = QString("UPDATE g_Player SET isLoggedIn='y', confirm=?, session_token=? WHERE id=%1;").arg(player.Id());
				ql.prepare(sq);
				ql.addBindValue(player.ConfirmationNumber());
				ql.addBindValue(player.SessionTokenHash());
				if(ql.exec())
				{
					(*it).m_Result = AuLoginSteamAttempt::Success;
					player.SetLoggedIn(true);

					// Include unit id, confirmation number, session token, and authority
					// to create empires with this result.
					(*it).m_AccountExpiry = player.AccountExpiry();
					(*it).m_AccountType = player.AccountType();
					(*it).m_ConfirmNum = player.ConfirmationNumber();
					(*it).m_SessionToken = rawSessionToken;
					(*it).m_PlayerId = player.Id();
					for(int iu=0; iu<6; iu++)
						(*it).m_UnitId[iu] = player.AvatarId(iu);

					// Query universe database for avatar information.
					if(!udb.isOpen())
						OpenUniverseDatabase(udb);
					if(udb.isOpen())
					{
						for(int iu=0; iu<6; iu++)
						{
							if((*it).m_UnitId[iu].IsNull())
								continue;
							QString sq;
							QSqlQuery qu(QString(), udb);
							sq = QString("SELECT name, sex, isLefty, hair, shave, dna, dna4, inv FROM a_Person WHERE id=%1;")
								.arg((*it).m_UnitId[iu].GetID());
							qu.prepare(sq);
							if(!qu.exec())
								qWarning() << "error: DtLoginDb::PerformQueuedOperations sq" << sq << "err" << qu.lastError();
							if(qu.next())
							{
								int qv = 0;	// query value index
								(*it).m_UnitName[iu] = qu.value(qv++).toString();
								(*it).m_UnitGender[iu] = (GENDER)qu.value(qv++).toInt();
								(*it).m_UnitHand[iu] = qu.value(qv++).toBool() ? LeftHanded : RightHanded;
								(*it).m_UnitHair[iu] = qu.value(qv++).toInt();
								(*it).m_UnitShave[iu] = qu.value(qv++).toInt();

								// DNA - nu style DNA takes precedence over the old style.
								QByteArray baol = qu.value(qv++).toByteArray();
								QByteArray banu = qu.value(qv++).toByteArray();
								if(banu.isEmpty())
								{
									// Nu is empty so assume old is ok.
									(*it).m_UnitDNA[iu] = new DhDNA(baol);
								}
								else
								{
									// Nu is not empty so use it.
									QDataStream in(banu);
									in.setVersion(QDataStream::Qt_5_7);
									(*it).m_UnitDNA[iu] = AuDNABase::ReadDynamic(in);
								}

								// Gear
								QByteArray ba = qu.value(qv++).toByteArray();
								if(!ba.isEmpty())
								{
									QDataStream in(ba);
									in.setVersion(QDataStream::Qt_4_1);
									AuGear gear;
									in >> gear;
									(*it).m_UnitArmor[iu] = gear.ArmorWorn();
									(*it).m_UnitClothes[iu] = gear.ClothingWorn();
									(*it).m_UnitHat[iu] = gear.HelmetOrHatWorn();
									const AuItem* item = gear.HelmetItemWorn();
									if(item)
										(*it).m_UnitVisor[iu] = item->State();
									else
										(*it).m_UnitVisor[iu] = 0;
								}
							}
							else
							{
								// The avatar was not found. The universe database was opened successfully. We must assume the
								// avatar no longer exists and delete the login database reference to the defunct atom id.
								QSqlQuery qdel(QString(), db);
								QString sqdel = QString("UPDATE g_Player SET idu%2=0 WHERE id=%1;").arg(player.Id()).arg(iu+1);
								qdel.prepare(sqdel);
								qdel.exec();
								(*it).m_UnitId[iu] = AuId();
							}
						}
					}
				}
				else
				{
					(*it).m_Result = AuLoginSteamAttempt::Failure;
				}
			}

			// Cache successful attempts.
			if(player.Id())
				CacheLoginAttempt((*it).m_ClientName, player);
		}
	}
#endif	// AUSTEAM

	// Player logout attempts
	if(!auLoginServerApp->m_LogoutAttempts.isEmpty())
	{
		for(QVector<AuLogoutAttempt>::iterator it = auLoginServerApp->m_LogoutAttempts.begin();
				it != auLoginServerApp->m_LogoutAttempts.end(); it++)
		{
			// Attempt to load the player account record.
			AuPlayerRec player;
			CheckLoginCache((*it).m_PlayerId, (*it).m_ConfirmNum, (*it).m_SessionToken, (*it).m_ClientName, player);
			if(!player.Id())
				player.Select((*it).m_PlayerId, (*it).m_ConfirmNum, (*it).m_SessionToken);

			if(player.Id() && player.IsLoggedIn())
			{
				QString sq;
				QSqlQuery ql(QString(), db);
				sq = QObject::tr("UPDATE g_Player SET isLoggedIn='n', confirm=0, session_token=NULL WHERE id=%1;").arg(player.Id());
				ql.prepare(sq);
				if(!ql.exec())
					qWarning("ERROR! PerformQueuedOperations - Player %d logout UPDATE FAILED.", player.Id());

				// Remove cache items upon logout.
				DeleteLoginCacheItem(player.Id());
			}
		}
		auLoginServerApp->m_LogoutAttempts.clear();
	}

	// Resolve login queries that have been posted.
	for(QVector<AuLoginQuery>::iterator it = auLoginServerApp->m_LoginQueries.begin();
			it != auLoginServerApp->m_LoginQueries.end(); it++)
	{
		if(!(*it).IsResolved())
		{
			// Attempt to load the player account record.
			AuPlayerRec player;
			CheckLoginCache((*it).m_PlayerId, (*it).m_ConfirmNum, (*it).m_SessionToken, (*it).m_ClientName, player);
			if(!player.Id())
				player.Select((*it).m_PlayerId, (*it).m_ConfirmNum, (*it).m_SessionToken);

			if(player.Id())
			{
				// Player record was selected.
				if(!player.IsLoggedIn() || player.AccountType() == ACCT_LockedOut)
					(*it).m_Result = AuLoginQuery::NotLoggedIn;
				else
				{
					// Player is logged in and confirmation number matches.
					(*it).m_Result = AuLoginQuery::LoggedIn;
					for(int iu=0; iu<6; iu++)
						(*it).m_UnitId[iu] = player.AvatarId(iu);
					(*it).m_AccountType = player.AccountType();
					(*it).m_AccountExpiry = player.AccountExpiry();

					// Refresh cache item for this player login.
					CacheLoginAttempt((*it).m_ClientName, player);
				}
			}
			else
			{
				// Player record was not selected.
				(*it).m_Result = AuLoginQuery::BadLogin;
			}
		}
	}

	// Resolve Unit queries that have been posted.
	for(QVector<AuUnitQuery>::iterator it = auLoginServerApp->m_UnitQueries.begin();
			it != auLoginServerApp->m_UnitQueries.end(); it++)
	{
		if(!(*it).IsResolved())
		{
			// Attempt to load the player account record.
			AuPlayerRec player;
			CheckLoginCache((*it).m_QueryUnit, (*it).m_ClientName, player);
			if(!player.Id())
				player.Select((*it).m_QueryUnit);

			if(player.Id())
			{
				// Player record was selected.
				(*it).m_Result = AuUnitQuery::Done;
				for(int iu=0; iu<6; iu++)
					(*it).m_UnitId[iu] = player.AvatarId(iu);

				// Refresh cache item for this player login.
				CacheLoginAttempt((*it).m_ClientName, player);
			}
			else
			{
				// Player record was not selected.
				(*it).m_Result = AuUnitQuery::BadUnit;
			}
		}
	}

	// Resolve Query Avatars queries that have been posted.
	for(QVector<AuQueryAvatars>::iterator it = auLoginServerApp->m_QueryAvatars.begin();
			it != auLoginServerApp->m_QueryAvatars.end(); it++)
	{
		if(!(*it).IsResolved())
		{
			AuPlayerRec::QueryAvatars((*it).m_ActiveIds, (*it).m_InactiveIds);
			(*it).m_Result = AuQueryAvatars::Done;
		}
	}

	// Resolve Query Avatars queries that have been posted.
	for(QVector<AuQueryAccountAvatars>::iterator it = auLoginServerApp->m_QueryAccountAvatars.begin();
			it != auLoginServerApp->m_QueryAccountAvatars.end(); it++)
	{
		if(!(*it).IsResolved())
		{
			// Attempt to load the player account record.
			AuPlayerRec player;
			CheckLoginCache((*it).m_AccountId, (*it).m_ConfirmNum, (*it).m_SessionToken, (*it).m_ClientName, player);
			if(!player.Id())
				player.Select((*it).m_AccountId, (*it).m_ConfirmNum, (*it).m_SessionToken);

			if(player.Id() && player.IsLoggedIn() && player.AccountType() != ACCT_LockedOut)
			{
				// Player record was selected.
				(*it).m_Result = AuQueryAccountAvatars::Done;
				for(int iu=0; iu<6; iu++)
					(*it).m_AvatarId[iu] = player.AvatarId(iu);

				// Query universe database for avatar information.
				if(!udb.isOpen())
					OpenUniverseDatabase(udb);
				if(udb.isOpen())
				{
					for(int iu=0; iu<6; iu++)
					{
						if((*it).m_AvatarId[iu].IsNull())
							continue;
						QString sq;
						QSqlQuery qu(QString(), udb);
						sq = QString("SELECT name FROM a_Person WHERE id=%1;")
							.arg((*it).m_AvatarId[iu].GetID());
						qu.prepare(sq);
						if(!qu.exec())
							qWarning() << "error: DtLoginDb::PerformQueuedOperations sq" << sq << "err" << qu.lastError();
						if(qu.next())
						{
							int qv = 0;	// query value index
							(*it).m_AvatarName[iu] = qu.value(qv++).toString();
						}
					}
				}

				// Refresh cache item for this player login.
				CacheLoginAttempt((*it).m_ClientName, player);
			}
			else
			{
				// Player record was not selected.
				(*it).m_Result = AuQueryAccountAvatars::BadLogin;
			}
		}
	}

	auLoginServerApp->m_LoginMutex.unlock();
	auLoginServerApp->m_LoginResultCond.wakeAll();

	// Snapshot contacts queues so PBKDF2/DB work runs outside m_LoginContactsMutex.
	QVector<AuLoginContacts> pendingContactsQueries;
	QVector<AuLoginContacts> localContactsUpdates;
	QVector<AuLoginContacts> localContactsAdds;
	QVector<AuLoginContacts> localContactsDeletes;
	QVector<AuLoginContacts> localContactAdds;
	QVector<AuLoginContacts> localContactDeletes;

	auLoginServerApp->m_LoginContactsMutex.lock();
	for(QVector<AuLoginContacts>::const_iterator it = auLoginServerApp->m_ContactsQueries.constBegin();
			it != auLoginServerApp->m_ContactsQueries.constEnd(); ++it)
	{
		if(!(*it).IsResolved())
			pendingContactsQueries.append(*it);
	}
	localContactsUpdates.swap(auLoginServerApp->m_ContactsUpdates);
	localContactsAdds.swap(auLoginServerApp->m_ContactsAdds);
	localContactsDeletes.swap(auLoginServerApp->m_ContactsDeletes);
	localContactAdds.swap(auLoginServerApp->m_ContactAdds);
	localContactDeletes.swap(auLoginServerApp->m_ContactDeletes);
	auLoginServerApp->m_LoginContactsMutex.unlock();

	// Requests for the Contacts list (buddies and squelchies)
	if(!pendingContactsQueries.isEmpty())
	{
		for(QVector<AuLoginContacts>::iterator it = pendingContactsQueries.begin();
				it != pendingContactsQueries.end(); ++it)
		{
			AuPlayerRec player;
			CheckLoginCache((*it).m_Name, (*it).m_PassCrypt, (*it).m_ClientName, player);
			if(!player.Id())
				player.Select((*it).m_Name, (*it).m_PassCrypt);

			if(player.Id() && player.IsLoggedIn())
			{
				(*it).m_Contacts.clear();
				AuContactRec contactrec;
				contactrec.Select(player.Id(), (*it).m_Contacts);
				(*it).m_Result = AuLoginContacts::Success;
			}
			else
				(*it).m_Result = AuLoginContacts::Failure;
		}

		auLoginServerApp->m_LoginContactsMutex.lock();
		for(QVector<AuLoginContacts>::const_iterator res = pendingContactsQueries.constBegin();
				res != pendingContactsQueries.constEnd(); ++res)
		{
			for(QVector<AuLoginContacts>::iterator dst = auLoginServerApp->m_ContactsQueries.begin();
					dst != auLoginServerApp->m_ContactsQueries.end(); ++dst)
			{
				if(!(*dst).IsResolved() && (*dst).m_ServerId == (*res).m_ServerId)
				{
					(*dst).m_Contacts = (*res).m_Contacts;
					(*dst).m_Result = (*res).m_Result;
					break;
				}
			}
		}
		auLoginServerApp->m_LoginContactsMutex.unlock();
		auLoginServerApp->m_LoginResultCond.wakeAll();
	}

	// Player contacts updates. Replaces all current with new list
	for(QVector<AuLoginContacts>::iterator it = localContactsUpdates.begin();
			it != localContactsUpdates.end(); ++it)
	{
		AuPlayerRec player;
		CheckLoginCache((*it).m_Name, (*it).m_PassCrypt, (*it).m_ClientName, player);
		if(!player.Id())
			player.Select((*it).m_Name, (*it).m_PassCrypt);

		if(player.Id() && player.IsLoggedIn())
		{
			AuContactRec contactrec;
			contactrec.Update(player.Id(), (*it).m_Contacts);
		}
	}

	// Player contacts updates. Add the list to the player's contacts
	for(QVector<AuLoginContacts>::iterator it = localContactsAdds.begin();
			it != localContactsAdds.end(); ++it)
	{
		AuPlayerRec player;
		CheckLoginCache((*it).m_Name, (*it).m_PassCrypt, (*it).m_ClientName, player);
		if(!player.Id())
			player.Select((*it).m_Name, (*it).m_PassCrypt);

		if(player.Id() && player.IsLoggedIn())
		{
			AuContactRec contactrec;
			contactrec.Add(player.Id(), (*it).m_Contacts);
		}
	}

	// Player contacts updates. Delete the list of contacts from the player's contacts
	for(QVector<AuLoginContacts>::iterator it = localContactsDeletes.begin();
			it != localContactsDeletes.end(); ++it)
	{
		AuPlayerRec player;
		CheckLoginCache((*it).m_Name, (*it).m_PassCrypt, (*it).m_ClientName, player);
		if(!player.Id())
			player.Select((*it).m_Name, (*it).m_PassCrypt);

		if(player.Id() && player.IsLoggedIn())
		{
			AuContactRec contactrec;
			contactrec.Delete(player.Id(), (*it).m_Contacts);
		}
	}

	// Player contacts updates. Add a single contact to the player's contacts
	for(QVector<AuLoginContacts>::iterator it = localContactAdds.begin();
			it != localContactAdds.end(); ++it)
	{
		AuPlayerRec player;
		CheckLoginCache((*it).m_Name, (*it).m_PassCrypt, (*it).m_ClientName, player);
		if(!player.Id())
			player.Select((*it).m_Name, (*it).m_PassCrypt);

		if(player.Id() && player.IsLoggedIn())
		{
			AuContactRec contactrec;
			contactrec.Add(player.Id(), (*it).m_Contact);
		}
	}

	// Player contacts updates. Delete a single contact from the player's contacts
	for(QVector<AuLoginContacts>::iterator it = localContactDeletes.begin();
			it != localContactDeletes.end(); ++it)
	{
		AuPlayerRec player;
		CheckLoginCache((*it).m_Name, (*it).m_PassCrypt, (*it).m_ClientName, player);
		if(!player.Id())
			player.Select((*it).m_Name, (*it).m_PassCrypt);

		if(player.Id() && player.IsLoggedIn())
		{
			AuContactRec contactrec;
			contactrec.Delete(player.Id(), (*it).m_ContactId);
		}
	}

	db.close();		// We don't keep the real database open.

	if(udb.isOpen())
		udb.close();
}

// Update login cache entry for a given player record.
void DtLoginDb::CacheLoginAttempt(const QString& clientName, const AuPlayerRec& player)
{
	return;	// We no longer cache logins so as not to be out of sync with the database. Servers no longer repeatedly log in.

	// Add/replace the cache item that corresponds to this login attempt
	// using the current date and time.
	AuLoginCacheItem cache;
	cache.m_ClientName = clientName;
	cache.m_LastAccess = QDateTime::currentDateTime();
	cache.m_PlayerRec = player;
	m_LoginCache.insert(player.LoginName(), cache);
}

// Try to load player record from the cache.
void DtLoginDb::CheckLoginCache(const QString& name, const QByteArray& passCrypt, const QString& clientName,
		AuPlayerRec& player) const
{
	if(m_LoginCache.contains(name))
	{
		// The player name is in the cache.
		const AuLoginCacheItem& cache = m_LoginCache[name];

		// Check the password and client name to insure two different clients
		// aren't checking in.
		if(cache.m_PlayerRec.PassCrypt() == passCrypt && cache.m_ClientName == clientName)
		{
			// Password and client name matches. Retrieve the record.
			player = cache.m_PlayerRec;
			//qDebug() << "DtLoginDb::CheckLoginCache HIT" << clientName
				//<< player.Id() << player.m_name << "acct" << player.AccountType();
		}
	}
}

// Try to load player record from the cache.
void DtLoginDb::CheckLoginCache(unsigned int playerId, unsigned int confirmNum, const QByteArray& sessionToken,
		const QString& clientName, AuPlayerRec& player) const
{
	const QByteArray tokenHash = AuUtil::HashSessionToken(sessionToken);
	if(tokenHash.size() != 32)
		return;
	for(QMap<QString, AuLoginCacheItem>::const_iterator lci = m_LoginCache.begin(); lci != m_LoginCache.constEnd(); lci++)
	{
		if((*lci).m_PlayerRec.Id() == playerId)
		{
			// The player id is in the cache.
			// Check the confirm number, session token hash, and client name to insure two different
			// clients aren't checking in.
			if((*lci).m_PlayerRec.ConfirmationNumber() == confirmNum &&
					AuUtil::ConstantTimeEquals((*lci).m_PlayerRec.SessionTokenHash(), tokenHash) &&
					(*lci).m_ClientName == clientName)
			{
				// Password and client name matches. Retrieve the record.
				player = (*lci).m_PlayerRec;
				//qDebug("Successful cache hit: playerId %d clientName %s", playerId, (const char*)clientName.toLatin1());
				//qDebug() << "DtLoginDb::CheckLoginCache HIT" << clientName
					//<< player.Id() << player.m_name << "acct" << player.AccountType();
				break;
			}
		}
	}
}

// Try to load player record from the cache.
void DtLoginDb::CheckLoginCache(const AuId& unitId, const QString& clientName, AuPlayerRec& player) const
{
	for(QMap<QString, AuLoginCacheItem>::const_iterator lci = m_LoginCache.begin(); lci != m_LoginCache.constEnd(); lci++)
	{
		if((*lci).m_PlayerRec.AvatarIndex(unitId) >= 0)
		{
			// The player id is in the cache.
			// Check the confirm number and client name to insure two different
			// clients aren't checking in.
			if((*lci).m_ClientName == clientName)
			{
				// Password and client name matches. Retrieve the record.
				player = (*lci).m_PlayerRec;
				//qDebug("Successful cache hit: playerId %d clientName %s", playerId, (const char*)clientName.toLatin1());
				//qDebug() << "DtLoginDb::CheckLoginCache HIT" << clientName
					//<< player.Id() << player.m_name << "acct" << player.AccountType();
				break;
			}
		}
	}
}

void DtLoginDb::DecayLoginCache()
{
	// Decay time must be at least the interval between city reports so the
	// worker servers stay in the cache until they shut down.
	// Scene clients update their login status at a longer interval than this
	// so they do NOT benefit from the cache. Otherwise, multiple clients could
	// use the same login account.
	int decaySecs = 15 * 60;
	QDateTime now = QDateTime::currentDateTime();
	QMap<QString, AuLoginCacheItem>::iterator lci = m_LoginCache.begin();
	while(lci != m_LoginCache.end())
	{
		if((*lci).m_LastAccess.secsTo(now) > decaySecs)
		{
			//qDebug() << "DtLoginDb::DecayLoginCache decayed" << (*lci).m_ClientName
				//<< (*lci).m_PlayerRec.Id() << (*lci).m_PlayerRec.m_name << "after" << (*lci).m_LastAccess.secsTo(now) << "secs";
			lci = m_LoginCache.erase(lci);
		}
		else
			lci++;
	}
}

void DtLoginDb::DeleteLoginCacheItem(unsigned int playerId)
{
	QMap<QString, AuLoginCacheItem>::iterator lci = m_LoginCache.begin();
	while(lci != m_LoginCache.end())
	{
		if((*lci).m_PlayerRec.Id() == playerId)
			lci = m_LoginCache.erase(lci);
		else
			lci++;
	}
}
