//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: aucompasswidget.cpp,v 1.2 2022/02/19 18:33:00 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "aucompasswidget.h"
//
#include <QPainter>
#include <QWheelEvent>

AuCompassWidget::AuCompassWidget(QWidget* parent) : QWidget(parent)
{
	m_Compass.load(":data/Compass.png");
	m_CompassShadow.load(":data/CompassShadow.png");
	m_Heading = 0;
	setAttribute(Qt::WA_OpaquePaintEvent, true);
}

AuCompassWidget::~AuCompassWidget()
{
}

QSize AuCompassWidget::sizeHint() const
{
	return m_Compass.size();
}

void AuCompassWidget::paintEvent(QPaintEvent* pe)
{
	QPainter p(this);

	// Fill background with a dark color.
	QBrush brBack(QColor(0,0,0));
	p.fillRect(0,0, width(),height(), brBack);

	if(width() > 0 && height() > 0)
	{
		// Cache compass images scaled to fit my rectangle, rescaling only when the widget size changes.
		if(m_ScaledSize != size())
		{
			if(width() < height())
			{
				m_ScaledCompassShadow = m_CompassShadow.scaledToWidth(width(), Qt::SmoothTransformation);
				m_ScaledCompass = m_Compass.scaledToWidth(width(), Qt::SmoothTransformation);
			}
			else
			{
				m_ScaledCompassShadow = m_CompassShadow.scaledToHeight(height(), Qt::SmoothTransformation);
				m_ScaledCompass = m_Compass.scaledToHeight(height(), Qt::SmoothTransformation);
			}
			m_ScaledSize = size();
		}

		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		int compx = width()/2;
		int compy = height()/2;
		p.translate(compx+5, compy+5);
		p.rotate(-m_Heading*RAD2DEG);
		p.drawImage(-m_ScaledCompassShadow.width()/2,-m_ScaledCompassShadow.height()/2, m_ScaledCompassShadow);
		p.setTransform(QTransform());	// Reset to identity matrix.
		p.translate(compx, compy);
		p.rotate(-m_Heading*RAD2DEG);
		p.drawImage(-m_ScaledCompass.width()/2,-m_ScaledCompass.height()/2, m_ScaledCompass);
		p.setWorldMatrixEnabled(false);
	}

	p.end();
	
	QWidget::paintEvent(pe);
}

