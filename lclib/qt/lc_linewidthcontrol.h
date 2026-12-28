#pragma once

class QAbstractButton;
class QLabel;
class QSlider;

// The edge line width in the preferences: a slider, the value next to it, and a button to type the width.
// Used by the LPub3D preferences and the Visual Editor preferences, so that both show and save the same width.
class lcLineWidthControl
{
public:
	lcLineWidthControl(QSlider* Slider, QLabel* Label, QAbstractButton* Button);

	void SetValue(float Value);

	float GetValue() const
	{
		return mValue;
	}

	void SetEnabled(bool Enabled);

protected:
	void UpdateRange();
	void EditValue();
	void ShowValue();

	QSlider* mSlider;
	QLabel* mLabel;
	QAbstractButton* mButton;
	float mValue = 1.0f;
	float mMinimum = 0.5f;
	float mMaximum = 10.0f;
};
