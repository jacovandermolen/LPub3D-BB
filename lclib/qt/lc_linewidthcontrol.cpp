#include "lc_global.h"
#include "lc_linewidthcontrol.h"
#include "lc_glextensions.h"


static const float gDefaultLineWidth = 1.0f;
static const float gMaximumLineWidth = 10.0f;
static const float gLineWidthStep = 0.125f;

lcLineWidthControl::lcLineWidthControl(QSlider* Slider, QLabel* Label, QAbstractButton* Button)
	: mSlider(Slider), mLabel(Label), mButton(Button)
{
	QObject::connect(mSlider, &QSlider::valueChanged, mSlider, [this](int Position)
	{
		mValue = qMin(mMinimum + static_cast<float>(Position) * gLineWidthStep, mMaximum);
		ShowValue();
	});

	QObject::connect(mButton, &QAbstractButton::clicked, mButton, [this]()
	{
		EditValue();
	});
}

void lcLineWidthControl::UpdateRange()
{
	mMinimum = 0.5f;
	mMaximum = gMaximumLineWidth;

	// Without a current context there is no answer, the range above is used then.
	if (!QOpenGLContext::currentContext())
		return;

	GLfloat Range[2] = { 0.0f, 0.0f };

#ifndef LC_OPENGLES
	if (QSurfaceFormat::defaultFormat().samples() > 1)
		glGetFloatv(GL_SMOOTH_LINE_WIDTH_RANGE, Range);
	else
#endif
		glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, Range);

	if (Range[0] > 0.0f && Range[1] >= Range[0])
	{
		mMinimum = qMin(Range[0], gDefaultLineWidth);
		mMaximum = qBound(gDefaultLineWidth, Range[1], gMaximumLineWidth);
	}
}

void lcLineWidthControl::SetValue(float Value)
{
	UpdateRange();

	// The slider moves in steps, but the exact width is kept until the slider is moved.
	const QSignalBlocker Blocker(mSlider);
	mSlider->setRange(0, qCeil((mMaximum - mMinimum) / gLineWidthStep));
	mSlider->setValue(qRound((Value - mMinimum) / gLineWidthStep));

	mValue = Value;
	ShowValue();
}

void lcLineWidthControl::ShowValue()
{
	mLabel->setText(QString::number(static_cast<double>(mValue), 'f', 3));
}

void lcLineWidthControl::SetEnabled(bool Enabled)
{
	mSlider->setEnabled(Enabled);
	mLabel->setEnabled(Enabled);
	mButton->setEnabled(Enabled);
}

void lcLineWidthControl::EditValue()
{
	QDialog Dialog(mButton->window());
	Dialog.setWindowTitle(QObject::tr("Edge Line Width"));
	Dialog.setWhatsThis(mButton->whatsThis());

	QDoubleSpinBox* SpinBox = new QDoubleSpinBox(&Dialog);
	SpinBox->setDecimals(3);
	SpinBox->setRange(static_cast<double>(mMinimum), static_cast<double>(mMaximum));
	SpinBox->setSingleStep(static_cast<double>(gLineWidthStep));
	SpinBox->setValue(static_cast<double>(mValue));
	SpinBox->selectAll();

	QDialogButtonBox* ButtonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, &Dialog);
	QObject::connect(ButtonBox, &QDialogButtonBox::accepted, &Dialog, &QDialog::accept);
	QObject::connect(ButtonBox, &QDialogButtonBox::rejected, &Dialog, &QDialog::reject);
	QObject::connect(ButtonBox->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, SpinBox, [SpinBox]()
	{
		SpinBox->setValue(static_cast<double>(gDefaultLineWidth));
	});

	QFormLayout* Layout = new QFormLayout(&Dialog);
	Layout->addRow(QObject::tr("Line width (%1 to %2):").arg(static_cast<double>(mMinimum)).arg(static_cast<double>(mMaximum)), SpinBox);
	Layout->addRow(ButtonBox);

	if (Dialog.exec() == QDialog::Accepted)
		SetValue(static_cast<float>(SpinBox->value()));
}
