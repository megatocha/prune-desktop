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
#include "mainwidget.h"
#include "settings/sections/settings_premium.h"
#include "ui/text/text_utilities.h"
#include "ui/toast/toast.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/tooltip.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_chat.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

#include <QtGui/QCursor>
#include <QtWidgets/QApplication>

namespace {

constexpr auto kHintDuration = crl::time(4000);

QPointer<Ui::ImportantTooltip> Current;
base::weak_ptr<Ui::Toast::Instance> CurrentToast;

[[nodiscard]] not_null<QWidget*> ToastParent(
		std::shared_ptr<ChatHelpers::Show> show) {
	const auto parent = show->toastParent();
	const auto window = show->resolveWindow();
	return (window
		&& !window->isLayerShown()
		&& window->uiShow()->toastParent() == parent)
		? window->content()->toastColumn()
		: parent;
}

void ShowToast(
		std::shared_ptr<ChatHelpers::Show> show,
		const QString &title,
		TextWithEntities text,
		Fn<void()> more) {
	const auto button = more
		? tr::lng_collectible_learn_more(tr::now)
		: QString();
	const auto lines = title.isEmpty() ? 1 : 2;
	const auto st = std::make_shared<style::Toast>(st::historyPremiumToast);
	const auto skip = st->padding.top();
	const auto size = st->style.font->height * lines;
	const auto &icon = st::settingsToastStarIcon;
	st->padding.setLeft(skip + icon.width() + skip);
	if (more) {
		st->padding.setRight(st::historyPremiumViewSet.style.font->width(button)
			- st::historyPremiumViewSet.width);
	}
	const auto weak = Ui::Toast::Show(ToastParent(show), {
		.text = (title.isEmpty()
			? std::move(text)
			: tr::bold(title).append('\n').append(std::move(text))),
		.st = st.get(),
		.attach = RectPart::Bottom,
		.acceptinput = true,
		.duration = kHintDuration,
	});
	CurrentToast = weak;
	const auto strong = weak.get();
	if (!strong) {
		return;
	}
	const auto widget = strong->widget();
	widget->lifetime().add([st] {});

	const auto star = Ui::CreateChild<Ui::RpWidget>(widget.get());
	star->setGeometry(skip, skip, icon.width(), size);
	star->setAttribute(Qt::WA_TransparentForMouseEvents);
	star->paintRequest() | rpl::on_next([=, &icon] {
		auto p = QPainter(star);
		icon.paintInCenter(p, star->rect());
	}, star->lifetime());
	star->show();

	if (!more) {
		return;
	}
	const auto view = Ui::CreateChild<Ui::RoundButton>(
		widget.get(),
		rpl::single(button),
		st::historyPremiumViewSet);
	view->show();
	rpl::combine(
		widget->sizeValue(),
		view->sizeValue()
	) | rpl::on_next([=](QSize outer, QSize inner) {
		view->moveToRight(
			0,
			(outer.height() - inner.height()) / 2,
			outer.width());
	}, view->lifetime());
	view->setClickedCallback([=] {
		if (const auto strong = weak.get()) {
			strong->hideAnimated();
		}
		more();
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
	if (const auto was = CurrentToast.get()) {
		was->hideAnimated();
	}
	auto text = args.text.empty()
		? tr::lng_prune_premium_hint(tr::now, tr::rich)
		: std::move(args.text);
	if (!args.show->session().premiumPossible()) {
		args.more = nullptr;
	}
	const auto parent = args.show->toastParent();
	const auto global = args.globalArea.isEmpty()
		? QRect(QCursor::pos(), QSize(1, 1)).marginsAdded(
			st::premiumHintCursorSkip)
		: args.globalArea;
	const auto area = QRect(
		parent->mapFromGlobal(global.topLeft()),
		global.size());
	if (args.toast || !parent->rect().contains(area.center())) {
		ShowToast(
			args.show,
			args.title,
			std::move(text),
			std::move(args.more));
	} else {
		if (args.more) {
			text.append(u"  "_q).append(tr::link(
				tr::semibold(tr::lng_collectible_learn_more(tr::now))));
		}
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
		.title = PremiumFeatureTitle(feature),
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

void ShowPremiumToast(
		std::shared_ptr<ChatHelpers::Show> show,
		PremiumFeature feature) {
	ShowPremiumHint({
		.show = show,
		.more = [=] { ShowPremiumPreviewBox(show, feature); },
		.title = PremiumFeatureTitle(feature),
		.toast = true,
	});
}
