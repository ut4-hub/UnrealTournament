// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "SUTButton.h"
#include "UnrealTournament.h"
#include "SlateBasics.h"
#include "Slate/SlateGameResources.h"
#include "../SUWindowsStyle.h"

#if !UE_SERVER

const float SPRING_DURATION = 0.35f;

void SUTButton::Construct(const FArguments& InArgs)
{
	SetRenderTransformPivot(FVector2D(0.5f,0.5f));

	OnButtonClick = InArgs._UTOnButtonClicked;
	UTOnMouseOver = InArgs._UTOnMouseOver;
	UTOnMouseExit = InArgs._UTOnMouseExit;
	WidgetTag = InArgs._WidgetTag;
	WidgetNameTag = InArgs._WidgetNameTag;

	bIsToggleButton = InArgs._IsToggleButton;

	NormalTextColor = InArgs._TextNormalColor.Get();
	HoverTextColor = InArgs._TextHoverColor.Get();
	FocusTextColor = InArgs._TextFocusColor.Get();
	PressedTextColor = InArgs._TextPressedColor.Get();
	DisabledTextColor = InArgs._TextDisabledColor.Get();
	bSpringButton = InArgs._bSpringButton;
	UTClickMethod = InArgs._ClickMethod;
	UTOnClicked = InArgs._OnClicked;

	if (InArgs._Text.IsSet())
	{
		SButton::Construct( SButton::FArguments()
			.Content()
			[
				SNew(SVerticalBox)
				+SVerticalBox::Slot()
				.HAlign(InArgs._CaptionHAlign)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.VAlign(VAlign_Center)
				
					.AutoWidth()
					[
						SAssignNew(TextLabel, STextBlock)
						.TextStyle(InArgs._TextStyle)
						.Text(InArgs._Text)
						.ColorAndOpacity(this, &SUTButton::GetLabelColor)
					]
					+ SHorizontalBox::Slot()
					.VAlign(VAlign_Center)
					.HAlign(InArgs._CaptionHAlign)
					.AutoWidth()
					[
						InArgs._Content.Widget
					]
				]
			]
			.ButtonStyle(InArgs._ButtonStyle)
			.HAlign(InArgs._HAlign)
			.VAlign(InArgs._VAlign)
			.ContentPadding(InArgs._ContentPadding)
			.ClickMethod(InArgs._ClickMethod)
			.TouchMethod(InArgs._TouchMethod)
			.DesiredSizeScale(InArgs._DesiredSizeScale)
			.ContentScale(InArgs._ContentScale)
			.ButtonColorAndOpacity(InArgs._ButtonColorAndOpacity)
			.ForegroundColor(InArgs._ForegroundColor)
			.IsFocusable(InArgs._IsFocusable)
			.PressedSoundOverride(InArgs._PressedSoundOverride)
			.HoveredSoundOverride(InArgs._HoveredSoundOverride)
			.OnClicked(InArgs._OnClicked)
		);
	
	}
	else
	{
		SButton::Construct( SButton::FArguments()
			.Content()
			[
				InArgs._Content.Widget
			]
			.ButtonStyle(InArgs._ButtonStyle)
			.TextStyle(InArgs._TextStyle)
			.HAlign(InArgs._HAlign)
			.VAlign(InArgs._VAlign)
			.ContentPadding(InArgs._ContentPadding)
			.Text(InArgs._Text)
			.ClickMethod(InArgs._ClickMethod)
			.TouchMethod(InArgs._TouchMethod)
			.DesiredSizeScale(InArgs._DesiredSizeScale)
			.ContentScale(InArgs._ContentScale)
			.ButtonColorAndOpacity(InArgs._ButtonColorAndOpacity)
			.ForegroundColor(InArgs._ForegroundColor)
			.IsFocusable(InArgs._IsFocusable)
			.PressedSoundOverride(InArgs._PressedSoundOverride)
			.HoveredSoundOverride(InArgs._HoveredSoundOverride)
			.OnClicked(InArgs._OnClicked)
		);
	}
}

FSlateColor SUTButton::GetLabelColor() const
{
	if (IsHovered()) return HoverTextColor;
	if (IsPressed()) return PressedTextColor;
	if (!IsEnabled()) return DisabledTextColor;
	if (HasAnyUserFocus()) return FocusTextColor;
	return NormalTextColor;;
}


FReply SUTButton::Pressed(int32 MouseButtonIndex)
{
	if(IsEnabled())
	{
		BePressed(); // SButton::Press() sets bIsPressed and plays the pressed sound
		
		if( UTClickMethod == EButtonClickMethod::MouseDown )
		{
			//get the reply from the execute function

			if (OnButtonClick.IsBound())
			{
				return OnButtonClick.Execute(MouseButtonIndex);
			}
			else if ( UTOnClicked.IsBound() )
			{
				return UTOnClicked.Execute();
			}

			return bIsToggleButton ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled().CaptureMouse( AsShared() );
		}
		else
		{
			//we need to capture the mouse for MouseUp events
			return FReply::Handled().CaptureMouse( AsShared() );
		}
	}
	return FReply::Unhandled();

}

FReply SUTButton::Released(int32 MouseButtonIndex, bool bIsUnderCusor)
{
	if ( IsEnabled() )
	{
		// SButton now requires that bIsPressed be true
		if( UTClickMethod != EButtonClickMethod::MouseDown )
		{
			if( bIsUnderCusor )
			{
				const bool bTriggerForMouseEvent = ( UTClickMethod == EButtonClickMethod::MouseUp || HasMouseCapture() );

				if( HasMouseCapture() && OnButtonClick.IsBound() )
				{
					if (!bIsToggleButton)
					{
						UnPressed();
					}
					return OnButtonClick.Execute(MouseButtonIndex).ReleaseMouseCapture();
				}
			}
		}

		if (!bIsToggleButton || !bIsUnderCusor)
		{
			UnPressed();
		}
	}

	return FReply::Unhandled().ReleaseMouseCapture();
}

FReply SUTButton::OnKeyDown( const FGeometry& MyGeometry, const FKeyEvent& InKeyboardEvent )
{
	//see if we pressed the Enter (Left Mouse) or Spacebar keys (Right Mouse) or DownArrow (Right Mouse)
	if(InKeyboardEvent.GetKey() == EKeys::Enter || InKeyboardEvent.GetKey() == EKeys::SpaceBar || InKeyboardEvent.GetKey() == EKeys::Down)
	{
		return Pressed(InKeyboardEvent.GetKey() == EKeys::Enter ? 0 : 1);
	}

	//if it was some other button, ignore it
	return FReply::Unhandled();
}

FReply SUTButton::OnKeyUp( const FGeometry& MyGeometry, const FKeyEvent& InKeyboardEvent )
{
	//see if we pressed the Enter (Left Mouse) or Spacebar keys (Right Mouse) or DownArrow (Right Mouse)
	if(InKeyboardEvent.GetKey() == EKeys::Enter || InKeyboardEvent.GetKey() == EKeys::SpaceBar || InKeyboardEvent.GetKey() == EKeys::Down)
	{
		return Released(InKeyboardEvent.GetKey() == EKeys::Enter ? 0 : 1, true);
	}

	//if it was some other button, ignore it
	return FReply::Unhandled();
}


FReply SUTButton::OnMouseButtonDown( const FGeometry& MyGeometry, const FPointerEvent& MouseEvent )
{
	return Pressed(MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ? 0 : 1);
}


FReply SUTButton::OnMouseButtonDoubleClick( const FGeometry& InMyGeometry, const FPointerEvent& InMouseEvent )
{
	return OnMouseButtonDown( InMyGeometry, InMouseEvent );
}


FReply SUTButton::OnMouseButtonUp( const FGeometry& MyGeometry, const FPointerEvent& MouseEvent )
{
	const bool bIsUnderMouse = MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition());
	FReply R = SButton::OnMouseButtonUp(MyGeometry, MouseEvent);
	Released(MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ? 0 : 1, bIsUnderMouse);
	return R;
}

void SUTButton::UnPressed()
{
	SButton::Release(); // protected virtual; clears SButton::bIsPressed (SButton.h:272)
	// PORTFIX (map-picker highlight): clear the sticky pressed visual set in BePressed().
	SetAppearPressed(false);
}

void SUTButton::BePressed()
{
	SButton::Press(); // protected virtual; sets SButton::bIsPressed (SButton.h:269) - required for SButton::OnMouseButtonUp to fire OnClicked
	// PORTFIX (map-picker highlight): toggle buttons must stay visually pressed until UnPressed().
	// In UE5.8, SButton::OnMouseButtonUp calls Release() (SButton.cpp:412), which clears bIsPressed
	// AND repaints the border back to Normal/Hovered via UpdatePressStateChanged(). So a BePressed()
	// made inside a MouseDown-click handler (e.g. the hub map tiles in SUTGameSetupDialog::SelectMap,
	// routed through SUTComboButton's ClickMethod::MouseDown) lost its pressed brush the moment the
	// mouse button was released. AppearPressed is the engine-sanctioned sticky pressed state:
	// IsPressed() returns bIsPressed || AppearPressed (SButton.h:186) and changing it re-runs
	// UpdatePressStateChanged() (SButton.cpp:41-45), so the pressed brush survives engine-internal
	// Release() calls. Gated to toggle buttons so momentary buttons keep normal press/release visuals.
	if (bIsToggleButton)
	{
		SetAppearPressed(true);
	}
}


void SUTButton::OnFocusLost( const FFocusEvent& InFocusEvent )
{
	if (!bIsToggleButton) SButton::OnFocusLost(InFocusEvent);
}

void SUTButton::OnMouseLeave( const FPointerEvent& MouseEvent ) 
{
	if (bSpringButton)
	{
		SetRenderTransform(FSlateRenderTransform(1.0f));
	}

	if (UTOnMouseExit.IsBound())
	{
		UTOnMouseExit.Execute(SharedThis(this));
	}

	if (bIsToggleButton)
	{
		// Call parent implementation
		SWidget::OnMouseLeave( MouseEvent );
	}
	else
	{
		SButton::OnMouseLeave( MouseEvent );
	}
}

void SUTButton::OnMouseEnter( const FGeometry& MyGeometry, const FPointerEvent& MouseEvent ) 
{
	if (bSpringButton)
	{
		SetRenderTransform(FSlateRenderTransform(1.075f));
	}
	if (UTOnMouseOver.IsBound())
	{
		UTOnMouseOver.Execute(SharedThis(this));
	}
	SButton::OnMouseEnter(MyGeometry, MouseEvent);
}




#endif