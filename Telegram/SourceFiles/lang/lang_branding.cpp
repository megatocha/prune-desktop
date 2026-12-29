/*
This file is part of Prune Desktop,
an unofficial Telegram client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "lang/lang_branding.h"

#include "base/flat_set.h"
#include "lang/lang_keys.h"

#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

namespace Lang {
namespace {

[[nodiscard]] bool NamesThisApp(ushort key) {
	static const auto keys = base::flat_set<ushort>{
		tr::lng_open_from_tray.base,
		tr::lng_quit_from_tray.base,
		tr::lng_tray_icon_text.base,
		tr::lng_bad_photo.base,
		tr::lng_bad_video.base,
		tr::lng_update_telegram.base,
		tr::lng_sure_save_language.base,
		tr::lng_settings_auto_start.base,
		tr::lng_settings_add_sendto.base,
		tr::lng_settings_passcode_lock_app.base,
		tr::lng_settings_use_winhello_about.base,
		tr::lng_settings_use_touchid_about.base,
		tr::lng_settings_use_applewatch_about.base,
		tr::lng_settings_use_systempwd_about.base,
		tr::lng_download_path_default_radio.base,
		tr::lng_local_storage_device_telegram.base,
		tr::lng_local_storage_device_usage.base,
		tr::lng_passcode_winhello_unlock.base,
		tr::lng_passcode_unlock_about.base,
		tr::lng_proxy_web_fallback.base,
		tr::lng_proxy_sponsor_about.base,
		tr::lng_message_unsupported.base,
		tr::lng_unsupported_message_text.base,
		tr::lng_unsupported_block_text.base,
		tr::lng_open_link_unsupported.base,
		tr::lng_theme_editor_need_unlock.base,
		tr::lng_group_call_mac_input.base,
		tr::lng_group_call_mac_accessibility.base,
		tr::lng_group_call_mac_recording.base,
		tr::lng_no_mic_permission.base,
		tr::lng_passport_app_out_of_date.base,
		tr::lng_export_progress.base,
		tr::lng_screen_reader_bar_text.base,
		tr::lng_screen_reader_confirm_text.base,
		tr::lng_stories_unsupported.base,
		tr::lng_mac_menu_show.base,
		tr::lng_wallet_protection_create_about.base,
		tr::lng_wallet_protection_retained.base,
		tr::lng_wallet_passcode_forgot_about.base,
	};
	return keys.contains(key);
}

[[nodiscard]] QString FindTranslation(
		const QJsonObject &translations,
		const QString &language) {
	auto parts = language.toLower().replace('_', '-').split('-');
	while (!parts.isEmpty()) {
		const auto value = translations.value(parts.join('-')).toString();
		if (!value.isEmpty()) {
			return value;
		}
		parts.removeLast();
	}
	return QString();
}

} // namespace

bool IgnoreCloudValue(ushort key) {
	return (key == tr::lng_intro_about.base)
		|| (key == tr::lng_about_text1.base);
}

QString ApplyBranding(ushort key, QString value) {
	value.replace(u"Telegram Desktop"_q, u"Prune Desktop"_q);
	if (NamesThisApp(key)) {
		value.replace(u"Telegram"_q, u"Prune"_q);
	}
	return value;
}

QString BrandedOriginalValue(ushort key) {
	return ApplyBranding(key, GetOriginalValue(key));
}

std::vector<OwnTranslation> OwnTranslations(const QStringList &languages) {
	auto file = QFile(u":/langs/prune_translations.json"_q);
	if (!file.open(QIODevice::ReadOnly)) {
		return {};
	}
	auto result = std::vector<OwnTranslation>();
	const auto keys = QJsonDocument::fromJson(file.readAll()).object();
	for (auto i = keys.begin(); i != keys.end(); ++i) {
		const auto translations = i.value()[u"translations"_q].toObject();
		for (const auto &language : languages) {
			const auto value = FindTranslation(translations, language);
			if (!value.isEmpty()) {
				result.push_back({ i.key().toUtf8(), value.toUtf8() });
				break;
			}
		}
	}
	return result;
}

} // namespace Lang
