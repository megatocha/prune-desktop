/*
This file is part of Prune Desktop,
an unofficial Telegram client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "data/data_chat_filters.h"

namespace Dialogs {
class Key;
} // namespace Dialogs

namespace Data {

class Folder;
class SavedMessages;
class Session;

// Puts local values missing in the server list next to the same neighbours
// they had in the saved list.
template <typename Value, typename IsLocal>
[[nodiscard]] std::vector<Value> MergeLocalOrder(
		std::vector<Value> server,
		const std::vector<Value> &saved,
		IsLocal &&isLocal) {
	auto after = std::optional<Value>();
	for (const auto &value : saved) {
		if (!ranges::contains(server, value)) {
			if (!isLocal(value)) {
				continue;
			}
			const auto i = after
				? ranges::find(server, *after) + 1
				: begin(server);
			server.insert(i, value);
		}
		after = value;
	}
	return server;
}

// Chats pinned above the limit that the server allows.
class LocalPins final {
public:
	explicit LocalPins(not_null<Session*> owner);

	[[nodiscard]] bool contains(const Dialogs::Key &key);
	void add(const Dialogs::Key &key);
	void remove(const Dialogs::Key &key);

	void saveOrder(Folder *folder);
	void saveOrder(not_null<SavedMessages*> saved);
	void restore(Folder *folder);
	void restore(not_null<SavedMessages*> saved);
	void restoreFor(const Dialogs::Key &key);

private:
	enum class ListId : uchar {
		Main,
		Archive,
		SavedMessages,
	};
	struct List {
		std::vector<PeerId> order; // Archive is PeerId().
		base::flat_set<not_null<PeerData*>> local;
		bool loaded = false;
	};

	[[nodiscard]] static ListId ListIdFor(Folder *folder);
	[[nodiscard]] static std::optional<ListId> ListIdFor(
		const Dialogs::Key &key);
	[[nodiscard]] static PeerData *PeerFor(const Dialogs::Key &key);

	[[nodiscard]] List &list(ListId id);
	void save(ListId id);
	void removeFrom(ListId id, not_null<PeerData*> peer);
	void saveOrder(ListId id, const std::vector<Dialogs::Key> &order);
	[[nodiscard]] std::vector<Dialogs::Key> restored(
		ListId id,
		const std::vector<Dialogs::Key> &order,
		Fn<Dialogs::Key(not_null<PeerData*>)> resolve);

	const not_null<Session*> _owner;
	base::flat_map<ListId, List> _lists;

};

// Folders, chats in folders and folder colors that the server won't store.
class LocalFilters final {
public:
	explicit LocalFilters(not_null<Session*> owner);

	[[nodiscard]] static bool IsLocal(FilterId id);
	[[nodiscard]] FilterId chooseId(
		const base::flat_set<FilterId> &used,
		const base::flat_set<FilterId> &removed = {}) const;

	// Remembers what the server can't store and returns the rest.
	[[nodiscard]] ChatFilter split(const ChatFilter &filter);
	[[nodiscard]] ChatFilter merge(ChatFilter filter);
	[[nodiscard]] std::vector<ChatFilter> merge(
		std::vector<ChatFilter> list);
	[[nodiscard]] std::vector<FilterId> mergeOrder(
		std::vector<FilterId> order);
	void remove(FilterId id);

	void saveOrder(const std::vector<FilterId> &order);
	[[nodiscard]] std::vector<FilterId> serverOrder(
		const std::vector<FilterId> &order) const;

	[[nodiscard]] bool tagsEnabled() const;
	void setTagsEnabled(bool enabled);

private:
	struct Part {
		// The whole filter if it is local, only the extra chats otherwise.
		ChatFilter filter;
		bool color = false;
	};

	void load();
	void save();
	[[nodiscard]] bool premium() const;

	const not_null<Session*> _owner;
	base::flat_map<FilterId, Part> _parts;
	base::flat_map<FilterId, std::optional<uint8>> _serverColors;
	std::vector<FilterId> _order;
	bool _loaded = false;

};

} // namespace Data
