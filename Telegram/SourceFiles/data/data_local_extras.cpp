/*
This file is part of Prune Desktop,
an unofficial Telegram client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "data/data_local_extras.h"

#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_folder.h"
#include "data/data_histories.h"
#include "data/data_premium_limits.h"
#include "data/data_saved_messages.h"
#include "data/data_saved_sublist.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "dialogs/dialogs_key.h"
#include "dialogs/dialogs_main_list.h"
#include "history/history.h"
#include "main/main_account.h"
#include "main/main_session.h"
#include "storage/serialize_common.h"
#include "storage/storage_account.h"
#include "ui/text/text_entity.h"

namespace Data {
namespace {

constexpr auto kVersion = 1;
constexpr auto kFirstLocalFilterId = FilterId(1000);
constexpr auto kFiltersPref = "local-filters"_cs;
constexpr auto kFilterTagsPref = "local-filter-tags"_cs;

using Histories = base::flat_set<not_null<History*>>;

[[nodiscard]] std::string_view PinsPref(int index) {
	constexpr auto kMain = "local-pins-main"_cs;
	constexpr auto kArchive = "local-pins-archive"_cs;
	constexpr auto kSavedMessages = "local-pins-saved"_cs;
	return !index ? kMain : (index == 1) ? kArchive : kSavedMessages;
}

void WritePeer(QDataStream &stream, not_null<PeerData*> peer) {
	const auto user = peer->asUser();
	const auto channel = peer->asChannel();
	stream
		<< SerializePeerId(peer->id)
		<< quint64(user
			? user->accessHash()
			: channel
			? channel->accessHash()
			: 0);
}

[[nodiscard]] PeerData *ReadPeer(
		QDataStream &stream,
		not_null<Session*> owner) {
	auto serialized = quint64();
	auto accessHash = quint64();
	stream >> serialized >> accessHash;
	const auto id = (stream.status() == QDataStream::Ok)
		? DeserializePeerId(serialized)
		: PeerId();
	if (!id) {
		return nullptr;
	}
	const auto result = owner->peer(id);
	if (const auto user = result->asUser(); user && !user->accessHash()) {
		user->setAccessHash(accessHash);
	} else if (const auto channel = result->asChannel()
		; channel && !channel->accessHash()) {
		channel->setAccessHash(accessHash);
	}
	return result;
}

template <typename Range>
void WriteHistories(QDataStream &stream, const Range &list) {
	stream << qint32(list.size());
	for (const auto &history : list) {
		WritePeer(stream, history->peer);
	}
}

[[nodiscard]] std::vector<not_null<History*>> ReadHistories(
		QDataStream &stream,
		not_null<Session*> owner) {
	auto count = qint32();
	stream >> count;
	auto result = std::vector<not_null<History*>>();
	while (count-- > 0 && stream.status() == QDataStream::Ok) {
		if (const auto peer = ReadPeer(stream, owner)) {
			result.push_back(owner->history(peer));
		}
	}
	return result;
}

void WriteFilter(QDataStream &stream, const ChatFilter &filter) {
	const auto title = filter.title();
	stream
		<< qint32(filter.id())
		<< title.text.text
		<< TextUtilities::SerializeTags(
			TextUtilities::ConvertEntitiesToTextTags(title.text.entities))
		<< filter.iconEmoji()
		<< qint32(filter.colorIndex() ? *filter.colorIndex() : -1)
		<< quint32(filter.flags().value());
	WriteHistories(stream, filter.always());
	WriteHistories(stream, filter.pinned());
	WriteHistories(stream, filter.never());
}

[[nodiscard]] ChatFilter ReadFilter(
		QDataStream &stream,
		not_null<Session*> owner) {
	auto id = qint32();
	auto text = QString();
	auto tags = QByteArray();
	auto icon = QString();
	auto color = qint32();
	auto rawFlags = quint32();
	stream >> id >> text >> tags >> icon >> color >> rawFlags;
	const auto always = ReadHistories(stream, owner);
	auto pinned = ReadHistories(stream, owner);
	const auto never = ReadHistories(stream, owner);
	const auto flags = ChatFilter::Flags::from_raw(rawFlags);
	const auto entities = TextUtilities::ConvertTextTagsToEntities(
		TextUtilities::DeserializeTags(tags, text.size()));
	return ChatFilter(
		id,
		{
			{ text, entities },
			!!(flags & ChatFilter::Flag::StaticTitle),
		},
		icon,
		(color >= 0) ? std::make_optional(uint8(color)) : std::nullopt,
		flags,
		{ always.begin(), always.end() },
		std::move(pinned),
		{ never.begin(), never.end() });
}

// Chats that were extra stay extra, so that the server part is stable.
[[nodiscard]] Histories TakeExtra(
		Histories &list,
		const std::vector<not_null<History*>> &pinned,
		const Histories &wasExtra,
		int limit) {
	const auto count = int(list.size()) - limit;
	if (count <= 0) {
		return {};
	}
	auto sorted = std::vector<not_null<History*>>(list.begin(), list.end());
	ranges::stable_sort(sorted, ranges::greater(), [&](
			not_null<History*> history) {
		return (wasExtra.contains(history) ? 2 : 0)
			+ (ranges::contains(pinned, history) ? 0 : 1);
	});
	const auto till = sorted.begin() + count;
	auto result = Histories(sorted.begin(), till);
	list = Histories(till, sorted.end());
	return result;
}

} // namespace

LocalPins::LocalPins(not_null<Session*> owner) : _owner(owner) {
}

LocalPins::ListId LocalPins::ListIdFor(Folder *folder) {
	return folder ? ListId::Archive : ListId::Main;
}

std::optional<LocalPins::ListId> LocalPins::ListIdFor(
		const Dialogs::Key &key) {
	if (const auto history = key.history()) {
		return ListIdFor(history->folder());
	} else if (const auto sublist = key.sublist()) {
		if (!sublist->parentChat()) {
			return ListId::SavedMessages;
		}
	}
	return std::nullopt;
}

PeerData *LocalPins::PeerFor(const Dialogs::Key &key) {
	if (const auto history = key.history()) {
		return history->peer;
	} else if (const auto sublist = key.sublist()) {
		return sublist->sublistPeer();
	}
	return nullptr;
}

LocalPins::List &LocalPins::list(ListId id) {
	auto &result = _lists[id];
	if (result.loaded) {
		return result;
	}
	result.loaded = true;

	const auto data = _owner->session().local().readPref<QByteArray>(
		PinsPref(int(id)));
	auto reader = Serialize::ByteArrayReader(data);
	auto version = qint32();
	auto count = qint32();
	reader >> version >> count;
	while (count-- > 0 && reader.ok()) {
		auto peerId = quint64();
		reader >> peerId;
		result.order.push_back(peerId
			? DeserializePeerId(peerId)
			: PeerId());
	}
	reader >> count;
	while (count-- > 0 && reader.ok()) {
		if (const auto peer = ReadPeer(reader, _owner)) {
			result.local.emplace(peer);
		}
	}
	return result;
}

void LocalPins::save(ListId id) {
	const auto &data = list(id);
	const auto key = PinsPref(int(id));
	const auto local = &_owner->session().local();
	if (data.local.empty()) {
		local->clearPref(key);
		return;
	}
	auto writer = Serialize::ByteArrayWriter();
	writer << qint32(kVersion) << qint32(data.order.size());
	for (const auto &peerId : data.order) {
		writer << (peerId ? SerializePeerId(peerId) : quint64());
	}
	writer << qint32(data.local.size());
	for (const auto &peer : data.local) {
		WritePeer(writer, peer);
	}
	local->writePref<QByteArray>(key, std::move(writer).result());
}

bool LocalPins::contains(const Dialogs::Key &key) {
	const auto id = ListIdFor(key);
	return id && list(*id).local.contains(PeerFor(key));
}

void LocalPins::add(const Dialogs::Key &key) {
	if (const auto id = ListIdFor(key)) {
		list(*id).local.emplace(PeerFor(key));
	}
}

void LocalPins::remove(const Dialogs::Key &key) {
	if (const auto history = key.history()) {
		removeFrom(ListId::Main, history->peer);
		removeFrom(ListId::Archive, history->peer);
	} else if (ListIdFor(key)) {
		removeFrom(ListId::SavedMessages, PeerFor(key));
	}
}

void LocalPins::removeFrom(ListId id, not_null<PeerData*> peer) {
	if (list(id).local.remove(peer)) {
		save(id);
	}
}

void LocalPins::saveOrder(Folder *folder) {
	saveOrder(ListIdFor(folder), _owner->pinnedChatsOrder(folder));
}

void LocalPins::saveOrder(not_null<SavedMessages*> saved) {
	saveOrder(ListId::SavedMessages, _owner->pinnedChatsOrder(saved));
}

void LocalPins::saveOrder(
		ListId id,
		const std::vector<Dialogs::Key> &order) {
	list(id).order = ranges::views::all(
		order
	) | ranges::views::transform([](const Dialogs::Key &key) {
		const auto peer = PeerFor(key);
		return peer ? peer->id : PeerId();
	}) | ranges::to_vector;
	save(id);
}

void LocalPins::restore(Folder *folder) {
	const auto id = ListIdFor(folder);
	if (list(id).local.empty()) {
		return;
	}
	auto moved = std::vector<not_null<PeerData*>>();
	auto order = restored(id, _owner->pinnedChatsOrder(folder), [&](
			not_null<PeerData*> peer) {
		const auto history = _owner->history(peer);
		if (!history->folderKnown()) {
			_owner->histories().requestDialogEntry(history);
			return Dialogs::Key();
		} else if (history->folder() != folder) {
			moved.push_back(peer);
			return Dialogs::Key();
		}
		return Dialogs::Key(history);
	});
	for (const auto &peer : moved) {
		removeFrom(id, peer);
	}
	_owner->chatsList(folder)->pinned()->applyOrder(std::move(order));
	_owner->notifyPinnedDialogsOrderUpdated();
}

void LocalPins::restore(not_null<SavedMessages*> saved) {
	const auto id = ListId::SavedMessages;
	if (saved->parentChat() || list(id).local.empty()) {
		return;
	}
	saved->chatsList()->pinned()->applyOrder(restored(
		id,
		_owner->pinnedChatsOrder(saved),
		[&](not_null<PeerData*> peer) {
			const auto sublist = saved->sublistLoaded(peer);
			return sublist ? Dialogs::Key(sublist) : Dialogs::Key();
		}));
	_owner->notifyPinnedDialogsOrderUpdated();
}

void LocalPins::restoreFor(const Dialogs::Key &key) {
	if (const auto history = key.history()) {
		restore(history->folder());
	} else if (const auto sublist = key.sublist()) {
		restore(&_owner->savedMessages());
	}
}

std::vector<Dialogs::Key> LocalPins::restored(
		ListId id,
		const std::vector<Dialogs::Key> &order,
		Fn<Dialogs::Key(not_null<PeerData*>)> resolve) {
	const auto &data = list(id);
	auto keys = base::flat_map<PeerId, Dialogs::Key>();
	auto server = std::vector<PeerId>();
	for (const auto &key : order) {
		const auto peer = PeerFor(key);
		const auto peerId = peer ? peer->id : PeerId();
		keys.emplace(peerId, key);
		if (!peer || !data.local.contains(peer)) {
			server.push_back(peerId);
		}
	}
	auto local = base::flat_set<PeerId>();
	for (const auto &peer : data.local) {
		if (const auto key = resolve(peer)) {
			keys.emplace(peer->id, key);
			local.emplace(peer->id);
		}
	}
	const auto merged = MergeLocalOrder(
		std::move(server),
		data.order,
		[&](PeerId peerId) { return local.contains(peerId); });
	return ranges::views::all(
		merged
	) | ranges::views::transform([&](PeerId peerId) {
		return keys[peerId];
	}) | ranges::to_vector;
}

LocalFilters::LocalFilters(not_null<Session*> owner) : _owner(owner) {
}

bool LocalFilters::IsLocal(FilterId id) {
	return (id >= kFirstLocalFilterId);
}

bool LocalFilters::premium() const {
	return _owner->session().premium();
}

FilterId LocalFilters::chooseId(
		const base::flat_set<FilterId> &used,
		const base::flat_set<FilterId> &removed) const {
	const auto limits = PremiumLimits(&_owner->session());
	const auto synced = ranges::count_if(used, [&](FilterId id) {
		return id && !IsLocal(id) && !removed.contains(id);
	});
	auto result = (synced < limits.dialogFiltersSynced())
		? FilterId(2)
		: kFirstLocalFilterId;
	while (used.contains(result)) {
		++result;
	}
	return result;
}

void LocalFilters::load() {
	if (_loaded) {
		return;
	}
	_loaded = true;

	auto reader = Serialize::ByteArrayReader(
		_owner->session().local().readPref<QByteArray>(kFiltersPref));
	auto version = qint32();
	auto count = qint32();
	reader >> version >> count;
	while (count-- > 0 && reader.ok()) {
		auto id = qint32();
		reader >> id;
		_order.push_back(id);
	}
	reader >> count;
	while (count-- > 0 && reader.ok()) {
		auto color = qint32();
		reader >> color;
		auto filter = ReadFilter(reader, _owner);
		if (reader.ok()) {
			const auto id = filter.id();
			_parts.emplace(id, Part{ std::move(filter), (color == 1) });
		}
	}
}

void LocalFilters::save() {
	auto writer = Serialize::ByteArrayWriter();
	writer << qint32(kVersion) << qint32(_order.size());
	for (const auto &id : _order) {
		writer << qint32(id);
	}
	writer << qint32(_parts.size());
	for (const auto &[id, part] : _parts) {
		writer << qint32(part.color ? 1 : 0);
		WriteFilter(writer, part.filter);
	}
	_owner->session().local().writePref<QByteArray>(
		kFiltersPref,
		std::move(writer).result());
}

ChatFilter LocalFilters::split(const ChatFilter &filter) {
	load();

	const auto id = filter.id();
	auto &part = _parts[id];
	if (IsLocal(id)) {
		part.filter = filter;
		save();
		return filter;
	}
	const auto limit = PremiumLimits(
		&_owner->session()
	).dialogFiltersChatsSynced();
	auto always = filter.always();
	auto never = filter.never();
	auto pinned = filter.pinned();
	auto extraAlways = TakeExtra(
		always,
		pinned,
		part.filter.always(),
		limit);
	auto extraNever = TakeExtra(never, {}, part.filter.never(), limit);
	const auto isExtra = [&](not_null<History*> history) {
		return extraAlways.contains(history);
	};
	auto order = ranges::any_of(pinned, isExtra)
		? pinned
		: std::vector<not_null<History*>>();
	pinned.erase(ranges::remove_if(pinned, isExtra), end(pinned));

	const auto serverColor = premium()
		? filter.colorIndex()
		: _serverColors[id];
	part.color = (filter.colorIndex() != serverColor);
	if (extraAlways.empty() && extraNever.empty() && !part.color) {
		_parts.remove(id);
	} else {
		part.filter = ChatFilter(
			id,
			{},
			{},
			filter.colorIndex(),
			{},
			std::move(extraAlways),
			std::move(order),
			std::move(extraNever));
	}
	save();
	return ChatFilter(
		id,
		filter.title(),
		filter.iconEmoji(),
		serverColor,
		filter.flags(),
		std::move(always),
		std::move(pinned),
		std::move(never));
}

ChatFilter LocalFilters::merge(ChatFilter filter) {
	load();

	const auto id = filter.id();
	_serverColors[id] = filter.colorIndex();
	const auto i = _parts.find(id);
	if (i == end(_parts)) {
		return filter;
	}
	const auto &part = i->second;
	auto always = filter.always();
	auto never = filter.never();
	for (const auto &history : part.filter.always()) {
		always.emplace(history);
	}
	for (const auto &history : part.filter.never()) {
		never.emplace(history);
	}
	auto pinned = MergeLocalOrder(
		filter.pinned(),
		part.filter.pinned(),
		[&](not_null<History*> history) {
			return part.filter.always().contains(history);
		});
	return ChatFilter(
		id,
		filter.title(),
		filter.iconEmoji(),
		((part.color && !premium())
			? part.filter.colorIndex()
			: filter.colorIndex()),
		filter.flags(),
		std::move(always),
		std::move(pinned),
		std::move(never));
}

std::vector<ChatFilter> LocalFilters::merge(std::vector<ChatFilter> list) {
	load();

	auto filters = base::flat_map<FilterId, ChatFilter>();
	auto order = std::vector<FilterId>();
	for (auto &filter : list) {
		const auto id = filter.id();
		order.push_back(id);
		filters.emplace(id, id ? merge(std::move(filter)) : ChatFilter());
	}
	auto removed = false;
	for (auto i = begin(_parts); i != end(_parts);) {
		if (IsLocal(i->first)) {
			filters.emplace(i->first, i->second.filter);
		} else if (!filters.contains(i->first)) {
			i = _parts.erase(i);
			removed = true;
			continue;
		}
		++i;
	}
	if (removed) {
		save();
	}
	const auto merged = mergeOrder(std::move(order));
	return ranges::views::all(
		merged
	) | ranges::views::transform([&](FilterId id) {
		return filters[id];
	}) | ranges::to_vector;
}

std::vector<FilterId> LocalFilters::mergeOrder(std::vector<FilterId> order) {
	load();

	// Without Premium the server always has "All chats" at the first place.
	const auto localAll = !premium()
		&& ranges::contains(_order, FilterId());
	if (localAll) {
		order.erase(ranges::remove(order, FilterId()), end(order));
	}
	auto result = MergeLocalOrder(std::move(order), _order, [&](FilterId id) {
		return id ? (IsLocal(id) && _parts.contains(id)) : localAll;
	});
	for (const auto &[id, part] : _parts) {
		if (IsLocal(id) && !ranges::contains(result, id)) {
			result.push_back(id);
		}
	}
	return result;
}

void LocalFilters::remove(FilterId id) {
	load();

	if (_parts.remove(id)) {
		save();
	}
}

void LocalFilters::saveOrder(const std::vector<FilterId> &order) {
	load();

	_order = order;
	save();
}

std::vector<FilterId> LocalFilters::serverOrder(
		const std::vector<FilterId> &order) const {
	auto result = order;
	result.erase(ranges::remove_if(result, IsLocal), end(result));
	if (!premium()) {
		ranges::stable_partition(result, [](FilterId id) { return !id; });
	}
	return result;
}

bool LocalFilters::tagsEnabled() const {
	return _owner->session().local().readPref<bool>(kFilterTagsPref);
}

void LocalFilters::setTagsEnabled(bool enabled) {
	_owner->session().local().writePref<bool>(kFilterTagsPref, enabled);
}

} // namespace Data
