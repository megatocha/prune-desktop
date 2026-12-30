/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

enum class PremiumFeature;

namespace ChatHelpers {
class Show;
} // namespace ChatHelpers

struct PremiumHintArgs {
	std::shared_ptr<ChatHelpers::Show> show;
	Fn<void()> more;
	TextWithEntities text; // Default is "Available with Premium".
	QRect globalArea; // Default is the mouse cursor position.
	bool top = false; // For those not caused by a click.
};

void ShowPremiumHint(PremiumHintArgs &&args);
void ShowPremiumHint(
	std::shared_ptr<ChatHelpers::Show> show,
	PremiumFeature feature,
	QRect globalArea = {});
void ShowPremiumHint(
	std::shared_ptr<ChatHelpers::Show> show,
	const QString &ref);
void ShowPremiumHintAtTop(
	std::shared_ptr<ChatHelpers::Show> show,
	PremiumFeature feature);
