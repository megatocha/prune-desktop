/*
This file is part of Prune Desktop,
an unofficial Telegram client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "settings/sections/settings_additional_features.h"

#include "data/data_additional_features.h"
#include "lang/lang_keys.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common_session.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include "styles/style_menu_icons.h"

namespace Settings {
namespace {

using namespace Builder;

void AddToggle(
		SectionBuilder &builder,
		SectionBuilder::ButtonArgs &&args,
		Fn<bool()> current,
		Fn<void(bool)> save) {
	args.toggled = rpl::single(current());
	if (const auto toggle = builder.addButton(std::move(args))) {
		toggle->toggledChanges(
		) | rpl::filter([=](bool toggled) {
			return (toggled != current());
		}) | rpl::on_next([=](bool toggled) {
			save(toggled);
		}, toggle->lifetime());
	}
}

void BuildAds(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_prune_ads_title());
	AddToggle(builder, {
		.id = u"additional/ads"_q,
		.title = tr::lng_prune_ads_show(),
		.icon = { &st::menuIconChannel },
		.keywords = {
			tr::lng_prune_ads_title(tr::now),
			u"ads"_q,
			u"sponsored"_q,
			u"messages"_q,
		},
	}, Data::AdsShown, Data::SetAdsShown);
	builder.addSkip();
	builder.addDividerText(tr::lng_prune_ads_about());
	builder.addSkip();
	AddToggle(builder, {
		.id = u"additional/proxy-sponsor"_q,
		.title = tr::lng_prune_proxy_sponsor_show(),
		.icon = { &st::menuIconNetwork },
		.keywords = {
			tr::lng_prune_ads_title(tr::now),
			u"ads"_q,
			u"proxy"_q,
			u"sponsor"_q,
		},
	}, Data::ProxySponsorShown, Data::SetProxySponsorShown);
	builder.addSkip();
	builder.addDividerText(tr::lng_proxy_sponsor_warning());
}

class AdditionalFeatures : public Section<AdditionalFeatures> {
public:
	AdditionalFeatures(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent();

};

const auto kMeta = BuildHelper({
	.id = AdditionalFeatures::Id(),
	.parentId = MainId(),
	.title = &tr::lng_prune_features_title,
	.icon = &st::menuIconCustomize,
}, BuildAds);

AdditionalFeatures::AdditionalFeatures(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

rpl::producer<QString> AdditionalFeatures::title() {
	return tr::lng_prune_features_title();
}

void AdditionalFeatures::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

} // namespace

Type AdditionalFeaturesId() {
	return AdditionalFeatures::Id();
}

} // namespace Settings
