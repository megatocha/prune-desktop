/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "boxes/premium_hint.h"

#include "base/event_filter.h"
#include "boxes/premium_preview_box.h"
#include "chat_helpers/compose/compose_show.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "settings/sections/settings_premium.h"
#include "ui/text/text_utilities.h"
#include "ui/toast/toast.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/tooltip.h"
#include "styles/style_boxes.h"
#include "styles/style_info.h"
#include "styles/style_settings.h"

#include <QtGui/QCursor>
#include <QtWidgets/QApplication>

namespace {

constexpr auto kHintDuration = crl::time(4000);

QPointer<Ui::ImportantTooltip> Current;

void ShowAtTop(
		std::shared_ptr<ChatHelpers::Show> show,
		TextWithEntities text,
		Fn<void()> more) {
	const auto toast = std::make_shared<base::weak_ptr<Ui::Toast::Instance>>();
	*toast = show->showToast({
		.text = std::move(text),
		.filter = [=](const ClickHandlerPtr &, Qt::MouseButton button) {
			if (button == Qt::LeftButton) {
				if (const auto strong = toast->get()) {
					strong->hideAnimated();
				}
				more();
			}
			return false;
		},
		.icon = &st::settingsToastStarIcon,
		.attach = RectPart::Top,
		.addToAttachSide = rpl::single(st::topBarHeight),
		.adaptive = true,
		.duration = kHintDuration,
	});
}

void ShowAtArea(
		not_null<QWidget*> parent,
		QRect area,
		TextWithEntities text,
		Fn<void()> more) {
	auto label = Ui::MakeNiceTooltipLabel(
		parent,
		rpl::single(std::move(text)),
		st::premiumHintMaxWidth,
		st::premiumHintLabel);
	const auto raw = label.data();
	const auto hint = Ui::CreateChild<Ui::ImportantTooltip>(
		parent.get(),
		std::move(label),
		st::premiumHint);
	Current = hint;

	const auto hide = [=] {
		hint->toggleAnimated(false);
	};
	raw->setClickHandlerFilter([=](const auto &...) {
		hide();
		more();
		return false;
	});
	hint->events() | rpl::on_next([=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Enter) {
			hint->hideAfter(std::numeric_limits<int>::max());
		} else if (e->type() == QEvent::Leave) {
			hint->hideAfter(kHintDuration);
		}
	}, hint->lifetime());
	base::install_event_filter(hint, qApp, [=](not_null<QEvent*> e) {
		const auto type = e->type();
		if ((type == QEvent::MouseButtonPress || type == QEvent::Wheel)
			&& !hint->rect().contains(hint->mapFromGlobal(QCursor::pos()))) {
			hide();
		}
		return base::EventFilterResult::Continue;
	});
	hint->setHiddenCallback([=] {
		hint->deleteLater();
	});
	hint->pointAt(area, RectPart::Top | RectPart::Center);
	hint->raise();
	hint->toggleAnimated(true);
	hint->hideAfter(kHintDuration);
}

} // namespace

void ShowPremiumHint(PremiumHintArgs &&args) {
	if (!args.show || !args.show->valid()) {
		return;
	}
	if (const auto was = Current.data()) {
		was->toggleAnimated(false);
	}
	auto text = args.text.empty()
		? tr::lng_prune_premium_hint(tr::now, tr::rich)
		: std::move(args.text);
	if (args.show->session().premiumPossible()) {
		text.append(u"  "_q).append(tr::link(
			tr::semibold(tr::lng_collectible_learn_more(tr::now))));
	}
	const auto parent = args.show->toastParent();
	const auto global = args.globalArea.isEmpty()
		? QRect(QCursor::pos(), QSize(1, 1)).marginsAdded(
			st::premiumHintCursorSkip)
		: args.globalArea;
	const auto area = QRect(
		parent->mapFromGlobal(global.topLeft()),
		global.size());
	if (args.top || !parent->rect().contains(area.center())) {
		ShowAtTop(args.show, std::move(text), std::move(args.more));
	} else {
		ShowAtArea(parent, area, std::move(text), std::move(args.more));
	}
}

void ShowPremiumHint(
		std::shared_ptr<ChatHelpers::Show> show,
		PremiumFeature feature,
		QRect globalArea) {
	ShowPremiumHint({
		.show = show,
		.more = [=] { ShowPremiumPreviewBox(show, feature); },
		.globalArea = globalArea,
	});
}

void ShowPremiumHint(
		std::shared_ptr<ChatHelpers::Show> show,
		const QString &ref) {
	ShowPremiumHint({
		.show = show,
		.more = [=] {
			if (const auto window = show->resolveWindow()) {
				Settings::ShowPremium(window, ref);
			}
		},
	});
}

void ShowPremiumHintAtTop(
		std::shared_ptr<ChatHelpers::Show> show,
		PremiumFeature feature) {
	ShowPremiumHint({
		.show = show,
		.more = [=] { ShowPremiumPreviewBox(show, feature); },
		.top = true,
	});
}
