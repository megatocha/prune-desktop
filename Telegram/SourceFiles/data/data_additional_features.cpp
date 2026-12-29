/*
This file is part of Prune Desktop,
an unofficial Telegram client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "data/data_additional_features.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "data/components/promo_suggestions.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"

namespace Data {
namespace {

constexpr auto kAdsShown = "additional-ads-shown"_cs;
constexpr auto kProxySponsorShown = "additional-proxy-sponsor-shown"_cs;

} // namespace

bool AdsShown() {
	return Core::App().settings().readPref<bool>(kAdsShown, false);
}

void SetAdsShown(bool shown) {
	Core::App().settings().writePref<bool>(kAdsShown, shown);
}

bool ProxySponsorShown() {
	return Core::App().settings().readPref<bool>(kProxySponsorShown, true);
}

void SetProxySponsorShown(bool shown) {
	Core::App().settings().writePref<bool>(kProxySponsorShown, shown);
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (const auto session = account->maybeSession()) {
			session->promoSuggestions().invalidate();
		}
	}
}

} // namespace Data
