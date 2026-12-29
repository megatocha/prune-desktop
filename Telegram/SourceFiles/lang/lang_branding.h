/*
This file is part of Prune Desktop,
an unofficial Telegram client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Lang {

[[nodiscard]] bool IgnoreCloudValue(ushort key);
[[nodiscard]] QString ApplyBranding(ushort key, QString value);
[[nodiscard]] QString BrandedOriginalValue(ushort key);

struct OwnTranslation {
	QByteArray key;
	QByteArray value;
};
[[nodiscard]] std::vector<OwnTranslation> OwnTranslations(
	const QStringList &languages);

} // namespace Lang
