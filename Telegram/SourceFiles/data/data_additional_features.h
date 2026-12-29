/*
This file is part of Prune Desktop,
an unofficial Telegram client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Data {

[[nodiscard]] bool AdsShown();
void SetAdsShown(bool shown);

[[nodiscard]] bool ProxySponsorShown();
void SetProxySponsorShown(bool shown);

} // namespace Data
