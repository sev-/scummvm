/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "common/algorithm.h"
#include "common/system.h"

#include "math/utils.h"

#include "director/director.h"
#include "director/flash/player.h"

namespace Director {

namespace Flash {

const uint32 kLastEvents = 1 << kEventInitialize | 1 << kEventConstruct | 1 << kEventLoad | 1 << kEventUnload;	// Of those which leave
const uint kMaxQueuedActions = 20000;	// A frame which goes to itself would not end

// Functions with these names get the events since version 6
static const char *const eventNames[] = {
	"onLoad", "onEnterFrame", "onUnload", "onMouseMove", "onMouseDown", "onMouseUp", "onKeyDown", "onKeyUp", "onData", nullptr,
	"onPress", "onRelease", "onReleaseOutside", "onRollOver", "onRollOut", "onDragOver", "onDragOut", nullptr, nullptr
};

void Clip::splitMatrix() {
	if (isSplit)
		return;

	isSplit = true;
	const double angle = atan2(matrix.skewX, matrix.scaleX);
	xScale = hypot(matrix.scaleX, matrix.skewX) * 100;
	yScale = hypot(matrix.skewY, matrix.scaleY) * 100;
	rotation = Math::rad2deg<double>(angle);
	skew = atan2(-matrix.skewY, matrix.scaleY) - angle;
}

void Clip::joinMatrix() {
	const double angle = Math::deg2rad<double>(rotation);
	matrix.scaleX = cos(angle) * xScale / 100;
	matrix.skewX = sin(angle) * xScale / 100;
	matrix.skewY = -sin(angle + skew) * yScale / 100;
	matrix.scaleY = cos(angle + skew) * yScale / 100;
}

void Clip::move(const Common::SWFMatrix &newMatrix) {
	matrix = newMatrix;
	isSplit = false;
}

void Player::clear() {
	_sounds.reset();
	_soundLevels = Levels();
	_script.reset();	// Nobody hears of the end
	for (auto &level : getLevels())
		remove(level);

	_main.reset(new Clip());
	_levels.clear();
	_levels.push_back(_main);
	_loads.clear();
	_finishedLoads.clear();
	_movies.clear();
	_button.reset();

	_dragged.reset();
	_focus.reset();
	_lastStop.reset();
	_isSelecting = false;

	_textFields.clear();
	_queue.clear();
	_initQueue.clear();
	_leaving.clear();
}

Script &Player::getScript() {
	if (!_script)
		_script.reset(new Script(*this, _movie->_version));
	return *_script;
}

void Player::start(const Movie &movie) {
	_movie = &movie;
	_main->frames = &movie._frames;
	_startTime = g_system->getMillis();
	goToFrame(_main, 0);
}

static uint findChild(const Clip &clip, int depth) {
	uint i = 0;
	while (i < clip.children.size() && clip.children[i]->depth < depth)
		i++;
	return i;
}

// Its actions do not run any more
void Player::remove(const Common::SharedPtr<Clip> &clip) {
	if (clip->isRemoved)
		return;

	clip->isRemoved = true;
	clip->mask.reset();
	clip->textTarget.reset();
	if (_sounds)
		_sounds->stopStream(clip.get());
	for (auto &child : clip->children)
		remove(child);
}

static bool hasAction(const Clip &clip, ClipEvent event) {
	for (uint i = 0; clip.clipActions && i < clip.clipActions->size(); i++)
		if ((*clip.clipActions)[i].events & 1 << event)
			return true;
	return false;
}

// Tells it and its sprites about their end, if they want to know
bool Player::unload(const Common::SharedPtr<Clip> &clip) {
	bool isWaiting = false;
	for (auto &child : clip->children)
		isWaiting |= unload(child);

	if (!clip->isLeaving && clip->frames && _areActionsEnabled) {
		const bool hasHandler = hasAction(*clip, kEventUnload) || (clip->object && _script->_version >= 6 && _script->has(clip->object, eventNames[kEventUnload]));
		if (hasHandler)
			queueEvent(clip, kEventUnload);
		isWaiting |= hasHandler;
	}

	clip->isLeaving = true;

	return isWaiting;
}

// For one which is no child any more. Scripts can reach it until its last actions have run, but its place is free
void Player::retire(Clip &parent, const Common::SharedPtr<Clip> &clip) {
	const Common::SharedPtr<Clip> kept = clip;
	if (!_script || !unload(kept)) {
		remove(kept);
		return;
	}

	kept->depth = -kept->depth - 1;
	parent.children.insert_at(findChild(parent, kept->depth), kept);
	_leaving.push_back(kept);
}

static bool isSameButton(const Clip &a, const Clip &b) {
	return a.parent == b.parent && a.character == b.character && a.depth == b.depth && a.ratio == b.ratio;
}

// Shows the parts of this state
void Player::setButtonState(Clip &button, ButtonState state) {
	static const byte partStates[] = { kButtonUp, kButtonOver, kButtonDown, kButtonOver };
	button.buttonState = state;
	_changes++;

	// All which do not belong to it go first, parts can share a depth
	for (auto &part : button.character->parts) {
		const uint i = findChild(button, part.placement.depth);
		if (!(part.states & partStates[state]) && i < button.children.size() && button.children[i]->depth == part.placement.depth
				&& button.children[i]->character == part.placement.character) {
			remove(button.children[i]);
			button.children.remove_at(i);
		}
	}

	for (auto &part : button.character->parts) {
		const uint i = findChild(button, part.placement.depth);
		const bool isTaken = i < button.children.size() && button.children[i]->depth == part.placement.depth;
		if ((part.states & partStates[state]) && !isTaken)
			place(button, part.placement);
	}
}

static void setEffects(Clip &clip, const Placement &placement) {
	if (clip.isScripted)
		return;
	if (placement.flags & Placement::kFilters)
		clip.filters = placement.filters;
	if (placement.flags & Placement::kBlendMode)
		clip.blendMode = placement.blendMode;
	if (placement.flags & Placement::kCache)
		clip.isCached = placement.isCached;
	if (placement.flags & Placement::kVisible)
		clip.isVisible = placement.isVisible;
	if (placement.flags & Placement::kBackground)
		clip.background = placement.background;
}

Common::SharedPtr<Clip> Player::place(Clip &clip, const Placement &placement) {
	const uint index = findChild(clip, placement.depth);
	const bool isTaken = index < clip.children.size() && clip.children[index]->depth == placement.depth;
	if (!placement.flags) {
		if (isTaken) {
			const Common::SharedPtr<Clip> old = clip.children[index];
			clip.children.remove_at(index);
			retire(clip, old);
		}

		return Common::SharedPtr<Clip>();
	}
	if (placement.flags & Placement::kMove) {
		if (!isTaken)
			return Common::SharedPtr<Clip>();

		Clip &child = *clip.children[index];
		if ((placement.flags & Placement::kCharacter) && child.character->type == placement.character->type) {
			child.character = placement.character;
			child.scale9Grid = placement.character->scale9Grid;
		}

		if ((placement.flags & Placement::kMatrix) && !child.isScripted)
			child.move(placement.matrix);
		if ((placement.flags & Placement::kColors) && !child.isScripted)
			child.colors = placement.colors;
		if (placement.flags & Placement::kRatio)
			child.ratio = placement.ratio;

		setEffects(child, placement);
		return clip.children[index];
	}
	if (!placement.character)
		return Common::SharedPtr<Clip>();

	Common::SharedPtr<Clip> child(new Clip());
	child->number = ++_clipCount;
	child->parent = &clip;
	child->character = placement.character;
	child->scale9Grid = placement.character->scale9Grid;
	child->depth = placement.depth;
	child->ratio = placement.ratio;
	child->maskDepth = placement.maskDepth;
	child->matrix = placement.matrix;
	child->colors = placement.colors;
	child->name = placement.name;
	setEffects(*child, placement);
	clip.children.insert_at(index, child);

	if (placement.character->type == Character::kSprite)
		child->frames = &placement.character->frames;
	if (child->canHaveObject() && child->name.empty())
		child->name = Common::String::format("instance%u", ++_nameCount);
	if (placement.character->type == Character::kEditText) {
		child->text.reset(new TextField(getMovie(clip), placement.character->editText));
		bindText(child);
	}

	if (placement.character->type == Character::kButton) {
		// It goes on for one which was removed
		const bool isTracked = _button && _button->isRemoved && isSameButton(*_button, *child);
		const ButtonState state = isTracked ? _button->buttonState : kButtonIdle;
		if (isTracked)
			_button = child;
		setButtonState(*child, state);
	}

	if (placement.clipActions.size())
		child->clipActions = &placement.clipActions;

	// If scripts have a class for it, they know only later
	const bool needsEvents = child->clipActions || !placement.character->exportName.empty();
	if (needsEvents) {
		getScript();
		queueEvent(child, kEventInitialize);
		queueEvent(child, kEventConstruct);
	}

	if (placement.character->type == Character::kSprite) {
		if (needsEvents && (child->clipActions || child->depth < kScriptDepth))
			queueEvent(child, kEventLoad);
		showFrame(child, 0);
		startSounds(child, 0);
	}

	return child;
}

static bool isSamePlace(const Clip &a, const Clip &b) {
	for (int i = 0; i < 4; i++)
		if (a.colors.factors[i] != b.colors.factors[i] || a.colors.sums[i] != b.colors.sums[i])
			return false;
	return a.matrix.scaleX == b.matrix.scaleX && a.matrix.scaleY == b.matrix.scaleY && a.matrix.skewX == b.matrix.skewX && a.matrix.skewY == b.matrix.skewY
		&& a.matrix.x == b.matrix.x && a.matrix.y == b.matrix.y;
}

// What is still there keeps its state when the timeline goes back
void Player::mergeChildren(Clip &clip, Common::Array<Common::SharedPtr<Clip> > &oldChildren) {
	for (auto &old : oldChildren) {
		const uint index = findChild(clip, old->depth);
		bool isKept = false;
		if (index < clip.children.size()) {
			Common::SharedPtr<Clip> &child = clip.children[index];
			isKept = old->depth == child->depth && old->character == child->character && old->ratio == child->ratio && old->maskDepth == child->maskDepth
				&& (old->frames || old->text || isSamePlace(*old, *child));

			if (isKept) {
				if (!old->isScripted) {
					old->move(child->matrix);
					old->colors = child->colors;
					old->filters = child->filters;
					old->blendMode = child->blendMode;
					old->isCached = child->isCached;
					old->background = child->background;
				}

				remove(child);
				child = old;
			}
		}
		if (isKept)
			continue;

		retire(clip, old);
		if (old == _button && index < clip.children.size() && isSameButton(*old, *clip.children[index])) {
			_button = clip.children[index];
			setButtonState(*_button, old->buttonState);
		}
	}
}

void Player::showFrame(const Common::SharedPtr<Clip> &clip, int frame) {
	Common::Array<Common::SharedPtr<Clip> > oldChildren;
	const bool isBack = frame <= clip->frame;
	const int first = isBack ? 0 : clip->frame + 1;

	if (isBack) {
		// Those of scripts and those which leave have nothing to do with the frames
		const uint start = findChild(*clip, 0), end = findChild(*clip, kScriptDepth);
		for (uint i = start; i < end; i++)
			oldChildren.push_back(clip->children[i]);
		clip->children.erase(clip->children.begin() + start, clip->children.begin() + end);
	}

	clip->frame = frame;
	const bool isMovie = !clip->parent || clip->movie;
	for (; isMovie && clip->initFrame <= frame && clip->initFrame < (int)clip->frames->size(); clip->initFrame++)
		for (auto &actions : (*clip->frames)[clip->initFrame].initActions)
			queue(_initQueue, clip, &actions);

	for (int i = first; i <= frame && i < (int)clip->frames->size(); i++) {
		// The actions run in the order in which the file has them and the sprites
		const Frame &current = (*clip->frames)[i];
		uint next = 0;
		for (uint j = 0; j <= current.placements.size(); j++) {
			for (; i == frame && _areActionsEnabled && next < current.actions.size() && current.actionPlaces[next] <= j; next++)
				queue(_queue, clip, &current.actions[next]);
			if (j < current.placements.size())
				place(*clip, current.placements[j]);
		}
	}

	mergeChildren(*clip, oldChildren);
	const int editTextFrame = getMovie(*clip)._editTextFrame;
	if (isMovie && editTextFrame >= 0 && frame >= editTextFrame)
		_hasEditText = true;
	_changes++;
}

void Player::setPlaying(const Common::SharedPtr<Clip> &clip, bool isPlaying) {
	clip->isPlaying = isPlaying;
	if (!isPlaying && _sounds)
		_sounds->stopStream(clip.get());
}

// shortcut: the frames follow the clock, not the stream. Matters if the clock and the mixer drift apart
void Player::startSounds(const Common::SharedPtr<Clip> &clip, int frame) {
	if (!_sounds || _isMuted || frame < 0 || frame >= (int)clip->frames->size())
		return;
	const Frame &current = (*clip->frames)[frame];
	for (auto &start : current.sounds)
		_sounds->start(start, clip);
	if (clip->isPlaying && !current.streamBlock.empty())
		_sounds->startStream(clip, *clip->frames, frame);
}

void Player::queueActions(const Common::SharedPtr<Clip> &clip, int frame) {
	if (!_areActionsEnabled || frame < 0 || frame >= (int)clip->frames->size())
		return;
	for (auto &actions : (*clip->frames)[frame].actions)
		queue(_queue, clip, &actions);
}

void Player::queue(Common::Array<QueuedAction> &list, const Common::SharedPtr<Clip> &clip, const Code *actions, int event) {
	QueuedAction action;
	action.clip = clip;
	action.actions = actions;
	action.event = event;
	list.push_back(action);
}

void Player::queueEvent(const Common::SharedPtr<Clip> &clip, ClipEvent event) {
	if (_areActionsEnabled && (event != kEventInitialize || g_director->getVersion() >= 900))
		queue(event == kEventInitialize || event == kEventConstruct ? _initQueue : _queue, clip, nullptr, event);
}

void Player::goToFrame(const Common::SharedPtr<Clip> &clip, int frame) {
	if (!clip->frames || clip->frames->empty())
		return;

	frame = CLIP<int>(frame, 0, clip->frames->size() - 1);
	if (frame == clip->frame)
		return;	// It has already run its actions
	if (frame != clip->frame + 1 && _sounds)
		_sounds->stopStream(clip.get());
	showFrame(clip, frame);
	startSounds(clip, frame);
}

static void collectClips(const Common::SharedPtr<Clip> &clip, Common::Array<Common::SharedPtr<Clip> > &clips) {
	if (clip->frames)
		clips.push_back(clip);
	for (auto &child : clip->children)
		collectClips(child, clips);
}

static void collectVisible(const Common::SharedPtr<Clip> &clip, Common::Array<Common::SharedPtr<Clip> > &clips) {
	if (!clip->isVisible)
		return;
	clips.push_back(clip);
	for (auto &child : clip->children)
		collectVisible(child, clips);
}

static void collectAll(const Common::SharedPtr<Clip> &clip, Common::Array<Common::SharedPtr<Clip> > &clips) {
	clips.push_back(clip);
	for (auto &child : clip->children)
		collectAll(child, clips);
}

static bool isLower(const Common::SharedPtr<Clip> &a, const Common::SharedPtr<Clip> &b) {
	return a->depth < b->depth;
}

static bool isNewer(const Common::SharedPtr<Clip> &a, const Common::SharedPtr<Clip> &b) {
	return a->number > b->number;
}

void Player::step(bool isLooping, bool isMoving) {
	// Sprites which appear in this step show their first frame
	Common::Array<Common::SharedPtr<Clip> > clips, loaded;
	for (auto &level : getLevels())
		collectClips(level, clips);

	Common::sort(clips.begin(), clips.end(), isNewer);
	if (isMoving && !_loads.empty()) {
		finishLoading(loaded);
		runActions();
	}

	for (auto &clip : clips) {
		if (clip->isRemoved || clip->isLeaving || Common::find(loaded.begin(), loaded.end(), clip) != loaded.end())
			continue;
		if (_script && (clip->object || clip->clipActions) && clip->loading != Clip::kUnreadable)
			queueEvent(clip, kEventEnterFrame);
		if (!clip->isPlaying || !isMoving)
			continue;

		if (clip->loading == Clip::kFailed)	// It never ends
			clip->frame++;
		else if (clip->frame + 1 < (int)clip->frames->size())
			goToFrame(clip, clip->frame + 1);
		else if (clip->frame > 0 && (isLooping || clip != _main))
			goToFrame(clip, 0);
		else
			setPlaying(clip, false);
	}

	runActions();
	const Common::Array<Load> finished = _finishedLoads;
	for (auto &load : finished)
		sendToLoader(load, "onLoadInit");
	_finishedLoads.clear();
	if (!finished.empty())
		runActions();
}

// Other movies

Common::Array<Common::SharedPtr<Clip> > Player::getLevels() const {
	return _levels;
}

Common::SharedPtr<Clip> Player::findLevel(const Common::String &name, bool isExact) const {
	const Common::String prefix = "_level", number = name.size() > prefix.size() ? name.substr(prefix.size()) : Common::String();
	if (Script::compareNames(name.substr(0, prefix.size()), prefix, isExact))
		for (auto &level : getLevels())
			if (number == Common::String::format("%d", g_director->getVersion() < 900 ? level->level : level->depth))
				return level;
	return Common::SharedPtr<Clip>();
}

Common::SharedPtr<Clip> Player::getRoot(const Clip &clip) const {
	const Clip *root = &clip;
	// Old movies can set the lock, but only newer ones around it or inside follow it
	while (root->parent && !(root->isRootLocked && MAX(getMovie(*root)._version, getMovie(*root->parent)._version) >= 7))
		root = root->parent;
	return getShared(root);
}

const Movie &Player::getMovie(const Clip &clip) const {
	const Clip *root = &clip;
	while (root && !root->movie)
		root = root->parent;
	return root ? *root->movie : *_movie;
}

bool Player::hasQueued(const Common::SharedPtr<Clip> &clip, ClipEvent event) const {
	for (auto &action : _queue)
		if (action.clip == clip && action.event == event)
			return true;
	return false;
}

bool Player::isWaitingFor(const Common::SharedPtr<Clip> &clip) const {
	for (auto &load : _loads)
		if (load.clip == clip)
			return true;
	return false;
}

int Player::getActionVersion(const Clip &clip) const {
	const int version = getMovie(clip.loading == Clip::kLoaded && clip.parent && getMovie(clip)._version == Movie::kPictureVersion ? *clip.parent : clip)._version;
	// An empty clip in an old movie only knows its own variables
	return version < 6 && clip.loading >= Clip::kUnloaded && clip.parent && g_director->getVersion() >= 900 ? 0 : version;
}

void Player::startLoading(const Common::SharedPtr<Clip> &clip, int level, const Common::String &url, bool hasVariables, Object *loader) {
	Load load;
	load.clip = clip;
	load.level = level;
	load.url = url;
	load.hasVariables = hasVariables;
	load.loader = loader;
	_loads.push_back(load);
}

void Player::reachObjects(Script &script) const {
	for (auto &level : getLevels())
		script.reachClip(*level);
	for (auto &load : _loads)
		script.reach(load.loader);
	for (auto &load : _finishedLoads)
		script.reach(load.loader);
}

void Player::sendToLoader(const Load &load, const char *event, const Value &first, const Value &second) {
	if (!load.loader || !_areActionsEnabled)
		return;

	Script &script = getScript();
	Values args;
	args.push_back(event);
	args.push_back(load.clip ? Value(script.getClipObject(load.clip)) : Value());

	if (first.type)
		args.push_back(first);
	if (second.type)
		args.push_back(second);
	script.callMethod(Value(load.loader), "broadcastMessage", args);
}

Common::SharedPtr<Movie> Player::loadMovie(const Common::String &url, bool isFlash8) {
	const Common::String key = url + (isFlash8 ? "|8" : "");	// It decides about pictures
	if (_movies.contains(key))
		return _movies[key];

	Common::SharedPtr<Movie> movie;
	Common::ScopedPtr<Common::SeekableReadStream> stream(openFile(url));
	if (!stream) {
		warning("Flash::Player::loadMovie(): %s is not there", url.c_str());
		return movie;
	}

	Common::Array<byte> data(stream->size());
	data.resize(stream->read(data.data(), data.size()));
	movie.reset(new Movie());
	const bool isNew = g_director->getVersion() >= 900;
	if (!movie->load(data, isNew) && !(isNew && movie->loadPicture(data, isFlash8))) {
		warning("Flash::Player::loadMovie(): %s is neither a movie nor a picture which this Flash knows", url.c_str());
		movie.reset(new Movie());
	}

	if (!movie->_missing.empty())
		warning("STUB: Flash::Player::loadMovie(): Tags of %s which have no effect:%s", url.c_str(), movie->_missing.c_str());
	_movies[key] = movie;

	return movie;
}

static const Timeline *getNoFrames() {
	static const Timeline frames;
	return &frames;
}

// The clip keeps its place, name and the handlers of its timeline, but not its variables
void Player::setContents(const Common::SharedPtr<Clip> &clip, const Common::SharedPtr<Movie> &movie, const Common::String &url, bool isFirst) {
	const bool isSilent = g_director->getVersion() < 900 && clip->loading == Clip::kUnreadable;
	if (isFirst && _areActionsEnabled && !isSilent && (clip->object || clip->clipActions))
		sendEvent(clip, kEventUnload);

	setPlaying(clip, false);
	const Common::Array<Common::SharedPtr<Clip> > children = clip->children;
	clip->children.clear();
	for (auto &child : children)
		retire(*clip, child);
	clip->drawing.reset();
	clip->maskDepth = 0;

	if (clip->object) {
		clip->object->properties.clear();
		clip->object->index.clear();
		clip->object->interfaces.clear();
		clip->object->watches.clear();
		clip->object->deleted = 0;
		clip->object->prototype = _script->getPrototype("MovieClip");
	}

	clip->movie = movie && movie->_size ? movie : Common::SharedPtr<Movie>();
	clip->url = url;
	clip->frames = movie ? &movie->_frames : getNoFrames();

	if (movie && !movie->_frames.empty())
		clip->loading = Clip::kLoaded;
	else if (url.empty())
		clip->loading = Clip::kUnloaded;
	else if (!clip->parent)
		clip->loading = Clip::kNoMovie;
	else
		clip->loading = movie && !movie->_size ? Clip::kUnreadable : Clip::kFailed;

	clip->initFrame = 0;
	clip->frame = -1;
	clip->isPlaying = clip->loading == Clip::kLoaded || clip->loading == Clip::kFailed;
	if (_script && !clip->parent && clip->loading == Clip::kLoaded)
		addVersion(*_script, clip);
	_changes++;
}

// For the handlers of its timeline, which go on
void Player::queueLoadEvents(const Common::SharedPtr<Clip> &clip) {
	const bool isOld = g_director->getVersion() < 900, isUnreadable = clip->loading == Clip::kUnreadable;

	// What was loaded before in this step does not count any more
	for (Common::Array<QueuedAction> *list : { &_initQueue, &_queue })
		for (uint i = 0; i < list->size(); i++)
			if ((*list)[i].clip == clip)
				list->remove_at(i--);
	if (!clip->clipActions || (isOld && isUnreadable))
		return;

	const bool isComplete = clip->loading == Clip::kLoaded || isUnreadable;
	const bool isInOldMovie = clip->parent && getMovie(*clip->parent)._version < 6;
	const bool isDataFirst = !isOld && isComplete && (isUnreadable || (isInOldMovie && !hasAction(*clip, kEventUnload)));
	queueEvent(clip, kEventInitialize);

	if (clip->loading == Clip::kUnloaded && !isInOldMovie)
		queueEvent(clip, kEventConstruct);
	if (isDataFirst)
		queueEvent(clip, kEventData);
	if (isOld || isComplete || isInOldMovie)
		queueEvent(clip, kEventLoad);
	if (isComplete && !isDataFirst)
		queueEvent(clip, kEventData);
}

Common::SharedPtr<Clip> Player::addLevel(int depth) {
	uint place = 0;
	while (place < _levels.size() && _levels[place]->depth < depth)
		place++;
	if (place < _levels.size() && _levels[place]->depth == depth)
		return _levels[place];

	Common::SharedPtr<Clip> level(new Clip());
	level->number = ++_clipCount;
	level->depth = level->level = depth;
	level->frames = getNoFrames();
	level->frame = 0;
	level->loading = Clip::kNoMovie;
	_levels.insert_at(place, level);

	return level;
}

void Player::removeLevel(const Common::SharedPtr<Clip> &level) {
	_levels.erase(Common::find(_levels.begin(), _levels.end(), level));
	if (_script && unload(level))
		_leaving.push_back(level);
	else
		remove(level);
	_changes++;
}

// Of what was loaded before in this step, if the clip hears that it goes
void Player::sendFirstEvents(const Common::SharedPtr<Clip> &clip) {
	const bool isInOldMovie = clip->parent && getMovie(*clip->parent)._version < 6;
	const Common::Array<QueuedAction> first = _initQueue, next = _queue;
	for (auto &action : first)
		if (action.clip == clip && !action.actions)
			sendEvent(clip, (ClipEvent)action.event);
	for (auto &action : next)
		if (action.clip == clip && action.event == kEventLoad && isInOldMovie)
			sendEvent(clip, kEventLoad);
}

void Player::finishLoading(Common::Array<Common::SharedPtr<Clip> > &changed) {
	const bool isOld = g_director->getVersion() < 900;
	const Common::Array<Load> loads = _loads;
	_loads.clear();

	Common::Array<Common::SharedPtr<Clip> > leaving;	// Still wait for their last event
	for (uint i = 0; i < loads.size(); i++) {
		Load load = loads[i];
		if (!load.clip)
			load.clip = findLevel(Common::String::format("_level%d", load.level), true);
		if (load.clip && load.clip->isRemoved)
			continue;

		if (load.clip && Common::find(leaving.begin(), leaving.end(), load.clip) != leaving.end()) {
			if (isOld) {	// The old contents get it, and only have the events
				uint place = 0;
				while (place < _queue.size() && (_queue[place].clip != load.clip || (!_queue[place].actions && _queue[place].event != kEventEnterFrame)))
					place++;

				QueuedAction action;
				action.clip = load.clip;
				if (!load.hasVariables) {
					action.event = kEventEnterFrame;
					_queue.insert_at(place, action);
				}

				action.event = load.hasVariables ? kEventData : kEventLoad;
				_queue.insert_at(place, action);
				continue;
			}

			if (!load.hasVariables)
				sendFirstEvents(load.clip);
		}

		const bool isEmpty = load.url.empty();
		const Common::SharedPtr<Movie> movie = isEmpty || load.hasVariables ? Common::SharedPtr<Movie>() : loadMovie(load.url, g_director->getVersion() >= 1100 && (!load.clip || !load.clip->parent || getMovie(*load.clip->parent).isFlash8()));
		if (!movie && !isEmpty && !load.hasVariables && (!load.clip || !load.clip->parent)) {	// The level stays as it is, newer originals crash
			sendToLoader(load, "onLoadError", "URLNotFound");
			continue;
		}

		if (movie && (load.clip ? !load.clip->parent && !load.clip->depth : !load.level)) {	// The new main movie is alone
			for (auto &level : getLevels())
				if (level != _main)
					removeLevel(level);

			_main->depth = 0;
			load.clip = _main;
		}

		if (load.clip && !load.clip->parent && load.clip != _main && !load.hasVariables) {	// Always a new one
			removeLevel(load.clip);
			load.clip.reset();
		}

		if (load.clip && !load.hasVariables && hasAction(*load.clip, kEventUnload) && !(isOld && load.clip->loading == Clip::kUnreadable))
			leaving.push_back(load.clip);

		if (isEmpty) {
			if (load.clip) {
				setContents(load.clip, Common::SharedPtr<Movie>(), "");
				queueLoadEvents(load.clip);
				const auto place = Common::find(changed.begin(), changed.end(), load.clip);
				if (place != changed.end())
					changed.erase(place);
			}

			continue;
		}

		if (!load.clip)
			load.clip = addLevel(load.level);

		if (load.hasVariables) {
			getScript().startLoading(Value(getScript().getClipObject(load.clip)), load.url);
			getScript().finishLoading();
			continue;
		}

		Common::String url = load.url;
		if (!isOld && !url.contains("://"))
			url = _url.substr(0, _url.rfind('/') + 1) + url;
		else if (!movie && isOld)
			url.clear();

		// The clip is empty at first. Levels get their movie after these events, pictures come before the last one
		const Value status = g_director->getVersion() >= 1100 ? Value(0) : Value();
		setContents(load.clip, Common::SharedPtr<Movie>(), url);

		if (movie) {
			const bool isLevel = !load.clip->parent, isPicture = movie->_version == Movie::kPictureVersion;
			sendToLoader(load, "onLoadStart");
			if (!isLevel && !isPicture)
				setContents(load.clip, movie, url, false);
			sendToLoader(load, "onLoadProgress", movie->_size, movie->_size);
			if (!isLevel && isPicture)
				setContents(load.clip, movie, url, false);

			sendToLoader(load, "onLoadComplete", status);
			if (isLevel)
				setContents(load.clip, movie, url, false);
			_finishedLoads.push_back(load);
		} else {
			sendToLoader(load, "onLoadError", "URLNotFound", status);
		}

		changed.push_back(load.clip);
		queueLoadEvents(load.clip);
		if (load.clip->clipActions && load.clip->loading != Clip::kUnreadable)
			queueEvent(load.clip, kEventEnterFrame);
		if (load.clip->loading == Clip::kFailed)
			load.clip->frame = 0;
		else
			goToFrame(load.clip, 0);
	}
}

void Player::runTimers() {
	if (!_script || !_areActionsEnabled)
		return;

	_script->step(getTime());

	for (uint i = 0; i < _script->_playingSounds.size(); i++) {
		TargetObject *sound = _script->_playingSounds[i];
		if (_sounds && _sounds->isPlaying(sound->number))
			continue;

		_script->_playingSounds.remove_at(i--);
		_script->callMethod(Value(sound), "onSoundComplete", Values());
	}
	runActions();
}

static Common::SharedPtr<Clip> findShared(const Common::SharedPtr<Clip> &from, const Clip *clip) {
	if (from.get() == clip)
		return from;
	for (auto &child : from->children)
		if (Common::SharedPtr<Clip> found = findShared(child, clip))
			return found;
	return Common::SharedPtr<Clip>();
}

Common::SharedPtr<Clip> Player::getShared(const Clip *clip) const {
	Common::SharedPtr<Clip> found;
	for (auto &level : getLevels())
		if (clip && !found)
			found = findShared(level, clip);
	return found;
}

// Which it is a part of
Common::SharedPtr<Clip> Player::getTimeline(const Clip &clip) const {
	const Clip *timeline = &clip;
	while (timeline && !timeline->frames)
		timeline = timeline->parent;
	return getShared(timeline);
}

void Player::changeButton(const Common::SharedPtr<Clip> &button, ButtonChange change) {
	static const ClipEvent buttonEvents[] = { kEventRollOver, kEventRollOut, kEventPress, kEventRelease, kEventDragOut, kEventDragOver, kEventReleaseOutside, kEventDragOver, kEventDragOut };
	static const ButtonState states[] = { kButtonOverUp, kButtonIdle, kButtonOverDown, kButtonOverUp, kButtonOutDown, kButtonOverDown, kButtonIdle, kButtonOverDown, kButtonIdle };
	if (button->frames) {
		static const char *const labels[] = { "_up", "_over", "_down", "_over" };
		button->buttonState = states[change];

		const int frame = getMovie(*button).findLabel(*button->frames, labels[button->buttonState]);
		if (frame >= 0) {
			setPlaying(button, false);
			goToFrame(button, frame);
		}

		queueEvent(button, buttonEvents[change]);
		_button = button->buttonState == kButtonIdle ? Common::SharedPtr<Clip>() : button;
		return;
	}

	setButtonState(*button, states[change]);
	if (_sounds && !_isMuted && change < ARRAYSIZE(button->character->buttonSounds))
		_sounds->start(button->character->buttonSounds[change], button);
	const Common::SharedPtr<Clip> timeline = getTimeline(*button);
	for (auto &action : button->character->buttonActions) {
		if (!_areActionsEnabled || !timeline || !(action.conditions & 1 << change))
			continue;

		queue(_queue, timeline, &action.actions);
	}

	if (_script && button->object)
		queueEvent(button, buttonEvents[change]);
	_button = button->buttonState == kButtonIdle ? Common::SharedPtr<Clip>() : button;
}

// A press gives the focus to a text, or takes it away
void Player::trackText(const Common::SharedPtr<Clip> &clip, bool isDown, bool isDoubleClick) {
	const bool wasSelecting = _isSelecting && getFocus();
	_isSelecting = isDown && (wasSelecting || (clip && clip->text));
	if (isDown && !wasSelecting)
		setFocus(_isSelecting ? clip : Common::SharedPtr<Clip>(), false);
	if (!_isSelecting && !wasSelecting)
		return;

	const Common::SharedPtr<Clip> focus = getFocus();
	if (!focus || !focus->text)		// A script has changed it
		return;

	const uint caret = focus->text->getCaretAt(getMouse(*focus));
	if (isDoubleClick) {
		focus->text->selectWord(caret);
		_isSelecting = false;
		_changes++;
		return;
	}

	focus->text->select(wasSelecting || isKeyDown(16) ? focus->text->_anchor : caret, caret);
	_changes++;
}

void Player::trackMouse(const Common::SharedPtr<Clip> &clip, bool isDown, bool isDoubleClick) {
	trackText(clip, isDown, isDoubleClick);
	const Common::SharedPtr<Clip> button = clip && clip->text ? Common::SharedPtr<Clip>() : clip;
	if (!hasButton())
		_button.reset();

	// When one is left, the next one can begin
	for (int i = 0; i < 2; i++) {
		const Common::SharedPtr<Clip> current = _button;
		const bool isSame = current == button;

		if (!current) {
			if (button && (!isDown || isMenu(*button)))
				changeButton(button, isDown ? kIdleToOverDown : kIdleToOverUp);
			break;
		}

		if (current->buttonState == kButtonOverUp) {
			if (!isSame)
				changeButton(current, kOverUpToIdle);
			else if (isDown)
				changeButton(current, kOverUpToOverDown);
		} else if (current->buttonState == kButtonOverDown) {
			if (!isSame)
				changeButton(current, isMenu(*current) ? kOverDownToIdle : kOverDownToOutDown);
			else if (!isDown)
				changeButton(current, kOverDownToOverUp);
		} else if (isSame) {
			changeButton(current, kOutDownToOverDown);
		} else if (!isDown) {
			changeButton(current, kOutDownToIdle);
		}

		if (_button)
			break;
	}

	runActions();
}

Common::SharedPtr<Clip> Player::findClip(const Common::SharedPtr<Clip> &from, const Common::String &path) {
	Common::Array<Common::SharedPtr<Clip> > clips;
	for (auto &level : getLevels())
		collectClips(level, clips);
	const Clip *clip = path.hasPrefix("/") ? getRoot(*from).get() : from.get();

	// A dot separates names, two of them are the one above
	Common::String name;
	for (uint i = 0; i <= path.size() && clip; i++) {
		const char c = i < path.size() ? path[i] : '/';
		if (c != '/' && (c != '.' || name == "." || (name.empty() && i + 1 < path.size() && path[i + 1] == '.'))) {
			name += c;
			continue;
		}

		if (name == ".." || name.equalsIgnoreCase("_parent")) {
			do
				clip = clip->parent;	// Buttons do not count
			while (clip && !clip->frames);
		} else if (name.equalsIgnoreCase("_root")) {
			clip = getRoot(*clip).get();
		} else if (name.hasPrefixIgnoreCase("_level")) {
			clip = findLevel(name, false).get();
		} else if (!name.empty() && !name.equalsIgnoreCase("this")) {
			const Clip *found = nullptr;
			for (auto &child : clip->children)
				if (!found && child->name.equalsIgnoreCase(name))
					found = child.get();

			clip = found;
		}

		name.clear();
	}

	for (auto &it : clips)
		if (it.get() == clip)
			return it;

	return Common::SharedPtr<Clip>();
}

void Player::runActions() {
	if (_isRunning)
		return;

	_isRunning = true;
	uint count = 0, first = 0;
	while ((!_initQueue.empty() || first < _queue.size()) && count++ < kMaxQueuedActions) {
		const bool isInit = !_initQueue.empty();
		const QueuedAction action = isInit ? _initQueue[0] : _queue[first++];

		if (isInit)
			_initQueue.remove_at(0);
		if (action.clip->isRemoved)
			continue;

		if (action.actions && !action.clip->isLeaving)
			getScript().run(action.clip, *action.actions);
		else if (!action.actions && (!action.clip->isLeaving || kLastEvents & 1 << action.event))
			sendEvent(action.clip, (ClipEvent)action.event);
	}

	for (uint i = 0; i < _leaving.size(); i++) {
		const Common::SharedPtr<Clip> clip = _leaving[i];
		remove(clip);
		for (uint j = 0; clip->parent && j < clip->parent->children.size(); j++)
			if (clip->parent->children[j] == clip)
				clip->parent->children.remove_at(j--);
	}

	_leaving.clear();
	_queue.clear();
	_initQueue.clear();
	_isRunning = false;
	if (_script)
		_script->collect();
}

void Player::sendEvent(const Common::SharedPtr<Clip> &clip, ClipEvent event) {
	Script &script = getScript();
	if (event == kEventConstruct && script._version >= 6 && clip->loading == Clip::kNothingLoaded && clip->character && !clip->character->exportName.empty())
		construct(clip);
	for (uint i = 0; clip->clipActions && i < clip->clipActions->size(); i++)
		if ((*clip->clipActions)[i].events & 1 << event)
			script.run(clip, (*clip->clipActions)[i].actions);

	// Functions do not hear of a movie which was loaded
	if (event == kEventData)
		return;

	if (event == kEventLoad) {
		const bool isLoadedAgain = clip->isLoaded;
		clip->isLoaded = true;

		// Others do not hear of it, whatever functions they have
		if (isLoadedAgain || (!clip->clipActions && !(clip->character && script._classes.getValOrDefault(clip->character->exportName, nullptr))))
			return;
	}

	// Keys only go to who has the focus
	if (script._version >= 6 && eventNames[event] && event != kEventKeyDown && event != kEventKeyUp)
		script.callHandler(clip, eventNames[event]);
}

// If scripts have registered a class for this character
void Player::construct(const Common::SharedPtr<Clip> &clip) {
	Script &script = getScript();
	Object *function = script._classes.getValOrDefault(clip->character->exportName, nullptr);
	if (!function)
		return;

	Object *object = script.getClipObject(clip);
	const Value prototype = script.get(function, "prototype");
	object->prototype = prototype.object;
	script.call(Value(function), Value(object), Values(), prototype.object);
}

// To all sprites, and to those who listen to Mouse or Key
void Player::sendToAll(ClipEvent event, const char *source) {
	if (!_script || !_areActionsEnabled)
		return;

	Common::Array<Common::SharedPtr<Clip> > clips;
	for (auto &level : getLevels())
		collectClips(level, clips);
	for (auto &clip : clips)
		if (clip->object || clip->clipActions)
			queueEvent(clip, event);

	runActions();
	Values args;
	args.push_back(eventNames[event]);
	_script->callMethod(_script->get(_script->_global, source), "broadcastMessage", args);
	runActions();
}

void Player::setMouse(const Common::Point32 &place, bool isDown) {
	const bool isMoved = _mouse != place, isChanged = _isMouseDown != isDown;
	_mouse = place;
	_isMouseDown = isDown;
	if (isMoved) {
		moveDragged();
		sendToAll(kEventMouseMove, "Mouse");
	}

	if (isChanged)
		sendToAll(isDown ? kEventMouseDown : kEventMouseUp, "Mouse");
}

// As the actions count them
static int getKeyNumber(int code, int ascii) {
	static const byte codes[] = { 37, 39, 36, 35, 45, 46, 0, 8, 0, 0, 0, 0, 13, 38, 40, 33, 34, 9, 27 };
	for (int i = 0; i < ARRAYSIZE(codes); i++)
		if (codes[i] == code)
			return i + 1;
	return ascii;
}

void Player::pressKey(int code, int ascii, bool isDown) {
	if (isDown)
		_keys[code] = true;
	else
		_keys.erase(code);

	_keyCode = code;
	_keyAscii = ascii;
	_isFocusSet = false;
	const int number = getKeyNumber(code, ascii);
	Common::Array<Common::SharedPtr<Clip> > clips;
	for (auto &level : getLevels())
		if (isDown && number && _areActionsEnabled)
			collectAll(level, clips);

	for (auto &clip : clips) {
		for (uint i = 0; clip->clipActions && i < clip->clipActions->size(); i++)
			if (((*clip->clipActions)[i].events & 1 << kEventKeyPress) && (*clip->clipActions)[i].key == number)
				queue(_queue, clip, &(*clip->clipActions)[i].actions);
		if (!clip->character || clip->character->type != Character::kButton)
			continue;
		for (auto &action : clip->character->buttonActions)
			if (action.conditions >> 9 == number)
				queue(_queue, getTimeline(*clip), &action.actions);
	}

	runActions();
	sendToAll(isDown ? kEventKeyDown : kEventKeyUp, "Key");
}

void Player::setFocus(const Common::SharedPtr<Clip> &clip, bool isAllSelected) {
	const Common::SharedPtr<Clip> old = getFocus();
	_isFocusSet = true;
	if (old == clip)
		return;

	_focus = clip;
	_hadFocus |= clip != nullptr;
	if (clip && clip->text)
		clip->text->select(0, isAllSelected ? clip->text->getText().size() : 0);
	_changes++;
	if (!_script || _script->_version < 6 || !_areActionsEnabled)
		return;

	const Value none(static_cast<Object *>(nullptr));
	const Value from = old ? Value(_script->getClipObject(old)) : none, to = clip ? Value(_script->getClipObject(clip)) : none;
	Values args;
	args.push_back(to);
	if (old)
		_script->callHandler(old, "onKillFocus", args);

	args[0] = from;
	if (clip)
		_script->callHandler(clip, "onSetFocus", args);
	args[0] = "onSetFocus";
	args.push_back(from);
	args.push_back(to);
	_script->callMethod(_script->get(_script->_global, "Selection"), "broadcastMessage", args);
	runActions();
}

// Its variable has a new value, and scripts hear of it
void Player::sendTyping(const Common::SharedPtr<Clip> &clip) {
	Script &script = getScript();
	_changes++;
	sendTextToVariable(clip);
	if (!_areActionsEnabled)
		return;

	if (const Common::SharedPtr<Clip> target = clip->textTarget) {
		const Common::String name = clip->textVariable + "_changed";
		const int frame = getMovie(*target).findLabel(*target->frames, name);
		script.getClipObject(target);

		if (frame >= 0)
			queueActions(target, frame);
		else
			script.callHandler(target, name.c_str());
	}

	if (script._version >= 6) {
		const Value self(script.getClipObject(clip));
		Values args;
		args.push_back(self);
		script.callHandler(clip, "onChanged", args);
		args.insert_at(0, "onChanged");
		script.callMethod(self, "broadcastMessage", args);
	}

	runActions();
}

void Player::typeKey(TextKey key, char letter, bool isControl, bool isExtended) {
	const Common::SharedPtr<Clip> focus = getFocus();
	if (key == kTextNothing || !focus || !focus->text)
		return;

	TextField &text = *focus->text;
	const EditText &style = text._style;
	const Common::U32String before = text.getText();
	const uint start = text.getSelectionStart(), end = text.getSelectionEnd();
	uint caret = text._caret;
	bool isMoved = true;
	Common::U32String typed;

	switch (key) {
	case kTextLeft:
		caret = isControl ? text.getNextWord(caret, false) : start != end && !isExtended ? start : caret - (caret ? 1 : 0);
		break;

	case kTextRight:
		caret = isControl ? text.getNextWord(caret, true) : start != end && !isExtended ? end : caret + 1;
		break;

	case kTextUp:
		caret = isControl ? caret : text.getNextLine(caret, -1);
		break;

	case kTextDown:
		caret = isControl ? caret : text.getNextLine(caret, 1);
		break;

	case kTextHome:
		caret = isControl ? 0 : text.getLineStart(caret);
		break;

	case kTextEnd:
		caret = isControl ? before.size() : text.getLineEnd(caret);
		break;

	case kTextInsert:
		_isOverwriting = !_isOverwriting;
		return;

	case kTextSelectAll:
		text.select(0, before.size());
		_changes++;
		return;

	case kTextCopy:
	case kTextCut:
		if (start != end && !style.isPassword)
			g_system->setTextInClipboard(before.substr(start, end - start));
		if (key == kTextCopy || style.isPassword)
			return;

		isMoved = false;
		break;

	case kTextPaste:
		if (!g_system->hasTextInClipboard())
			return;

		typed = g_system->getTextFromClipboard();
		isMoved = false;
		break;

	case kTextEnter:
		if (!style.isMultiline)
			return;

		typed = Common::U32String("\r");
		isMoved = false;
		break;

	case kTextLetter:
		typed += (Common::u32char_type_t)(byte)letter;
		isMoved = false;
		break;

	default:
		isMoved = false;
	}

	if (isMoved) {
		text.select(isExtended ? text._anchor : MIN<uint>(caret, before.size()), caret);
		_changes++;
		return;
	}

	if (!style.isInput)
		return;

	if (start == end && key == kTextBackspace && start)
		text.select(start - 1, start);
	else if (start == end && key == kTextDelete)
		text.select(start, start + 1);

	const Value allowed = focus->object ? _script->get(focus->object, "restrict") : Value();
	const Common::U32String letters = allowed.type == Value::kString ? decodeText(_script->_version, allowed.string) : Common::U32String();
	text.type(typed, allowed.type == Value::kString ? &letters : nullptr, _isOverwriting && key == kTextLetter);
	_changes++;
	if (text.getText() != before)
		sendTyping(focus);
}

void Player::leaveTexts() {
	setFocus(Common::SharedPtr<Clip>(), false);
	_lastStop.reset();
	_isFocusSet = false;
}

bool Player::tab(bool isBack) {
	struct Stop {
		Common::SharedPtr<Clip> clip;
		int weight;

		static bool isFirst(const Stop &a, const Stop &b) { return a.weight < b.weight; }
	};
	if (_isFocusSet) {	// The key has done something else
		_isFocusSet = false;

		return true;
	}

	// These wait for a click or a script
	if (g_director->getVersion() >= 1150 && !_hadFocus)
		return false;

	Common::Array<Common::SharedPtr<Clip> > clips;
	for (auto &level : getLevels())
		collectVisible(level, clips);
	Common::Array<Stop> stops;
	bool isNumbered = false;	// If one of them has a number, the others are no stops
	for (auto &clip : clips) {
		if (clip->text ? !clip->text->_style.isInput : !isButton(*clip))
			continue;

		const Value isEnabled = clip->object ? _script->get(clip->object, "tabEnabled") : Value();
		if (isEnabled.type && !isEnabled.isUndefined() && !_script->toBoolean(isEnabled))
			continue;

		const Value number = clip->object ? _script->get(clip->object, "tabIndex") : Value();
		const bool hasNumber = number.type == Value::kNumber;
		if (hasNumber && !isNumbered)
			stops.clear();
		isNumbered |= hasNumber;
		if (hasNumber != isNumbered)
			continue;

		Stop stop;
		stop.clip = clip;
		stop.weight = hasNumber ? _script->toInt(number) : getTabWeight(*clip);
		stops.push_back(stop);
	}

	Common::sort(stops.begin(), stops.end(), Stop::isFirst);
	if (stops.empty())
		return false;

	const Common::SharedPtr<Clip> last = getFocus() ? getFocus() : _lastStop && !_lastStop->isRemoved ? _lastStop : Common::SharedPtr<Clip>();
	const int count = stops.size();
	int next = isBack ? count - 1 : 0;
	if (last) {
		int weight = getTabWeight(*last);
		for (auto &stop : stops)
			if (stop.clip == last)
				weight = stop.weight;
		while (next >= 0 && next < count && (isBack ? stops[next].weight >= weight : stops[next].weight <= weight))
			next += isBack ? -1 : 1;
	}

	// Newer players do not begin again, and never go back
	const bool isOld = g_director->getVersion() < 900;
	if (!isOld && (isBack || next >= count))
		return false;

	next = (next + count) % count;
	const Common::SharedPtr<Clip> stop = stops[next].clip;
	_lastStop = isOld ? stop : last;
	setFocus(stop, true);
	_isFocusSet = false;

	return true;
}

bool Player::isMenu(const Clip &clip) {
	const Value value = clip.object ? _script->get(clip.object, "trackAsMenu") : Value();
	return value.type ? _script->toBoolean(value) : clip.character && clip.character->isMenu;
}

// Also sprites are buttons if they have an event or a function for the mouse
bool Player::isButton(const Clip &clip) {
	if (clip.object) {
		const Value isEnabled = _script->get(clip.object, "enabled");
		if (isEnabled.type && !_script->toBoolean(isEnabled))
			return false;
	}

	if (clip.character && clip.character->type == Character::kButton)
		return true;
	if (!clip.frames || !clip.parent)
		return false;

	uint32 events = 0;
	for (uint i = 0; clip.clipActions && i < clip.clipActions->size(); i++)
		events |= (*clip.clipActions)[i].events;
	for (int event = kEventPress; event <= kEventDragOut; event++)
		if ((events & 1 << event) || (clip.object && _script->_version >= 6 && _script->has(clip.object, eventNames[event])))
			return true;

	return false;
}

Common::Array<Common::SharedPtr<Clip> > Player::getQueuedClips() const {
	Common::Array<Common::SharedPtr<Clip> > clips;
	for (auto &action : _queue)
		clips.push_back(action.clip);
	for (auto &action : _initQueue)
		clips.push_back(action.clip);
	return clips;
}

Common::String Player::getPath(const Common::SharedPtr<Clip> &clip, bool hasSlashes) const {
	Common::String path;
	const Clip *it = clip.get();
	for (; it->parent; it = it->parent)
		path = (hasSlashes ? "/" : ".") + it->name + path;
	const Common::String level = Common::String::format("_level%d", it->level);
	return !hasSlashes || it->level ? level + path : path.empty() ? "/" : path;
}

int Player::findFrame(const Common::SharedPtr<Clip> &clip, const Common::String &name) const {
	if (!clip->frames)
		return -1;
	const int frame = getMovie(*clip).findLabel(*clip->frames, name);
	const double number = frame < 0 ? parseNumber(name, 5) : 0;
	return frame >= 0 ? frame : number >= 1 ? (int)MIN<double>(number, 65536) - 1 : -1;
}

Common::SharedPtr<Clip> Player::attach(const Common::SharedPtr<Clip> &parent, const Character &character, const Common::String &name, int depth, const Value &properties) {
	if (depth < -kScriptDepth || depth > 2130690045 || !parent->frames)
		return Common::SharedPtr<Clip>();

	Placement placement;
	placement.depth = depth + kScriptDepth;
	place(*parent, placement);	// Nothing, so that the place is free
	placement.flags = Placement::kCharacter;
	placement.character = &character;
	placement.name = name;

	const Common::SharedPtr<Clip> clip = place(*parent, placement);
	if (!clip)
		return clip;

	Script &script = getScript();
	Object *object = script.getClipObject(clip);
	Common::StringArray names;
	if (properties.object)
		script.listNames(properties.object, names);
	for (uint i = names.size(); i > 0; i--)
		script.set(object, names[i - 1], script.get(properties.object, names[i - 1]));

	// The script goes on with the finished object
	for (uint i = 0; i < _initQueue.size(); i++) {
		if (_initQueue[i].clip != clip)
			continue;

		const int event = _initQueue[i].event;
		_initQueue.remove_at(i--);
		sendEvent(clip, (ClipEvent)event);
	}

	// Only if its class has one, not if the script sets it afterwards
	if (script._version >= 6 && script.has(object, eventNames[kEventLoad]))
		queueEvent(clip, kEventLoad);
	_changes++;

	return clip;
}

Common::SharedPtr<Clip> Player::duplicate(const Common::SharedPtr<Clip> &clip, const Common::String &name, int depth) {
	if (!clip->parent || !clip->character || clip->loading > Clip::kCreated)
		return Common::SharedPtr<Clip>();

	const Common::SharedPtr<Clip> copy = attach(getShared(clip->parent), *clip->character, name, depth - kScriptDepth, Value());
	if (!copy)
		return copy;

	copy->move(clip->matrix);
	copy->colors = clip->colors;
	copy->loading = clip->loading;
	copy->filters = clip->filters;
	copy->blendMode = clip->blendMode;
	copy->isCached = clip->isCached;
	copy->background = clip->background;
	copy->ratio = clip->ratio;
	copy->clipActions = clip->clipActions;
	if (clip->drawing)
		copy->drawing.reset(new Drawing(*clip->drawing));

	return copy;
}

void Player::removeClip(const Common::SharedPtr<Clip> &clip) {
	if (!clip->parent || clip->depth < kScriptDepth)
		return;
	Placement placement;
	placement.depth = clip->depth;
	place(*clip->parent, placement);
	_changes++;
}

void Player::changeDepth(const Common::SharedPtr<Clip> &clip, int depth) {
	if (depth < 0 || clip->depth == depth)
		return;

	Common::Array<Common::SharedPtr<Clip> > &children = clip->parent ? clip->parent->children : _levels;
	const Common::SharedPtr<Clip> kept = clip;
	for (auto &other : children)
		if (other->depth == depth)
			other->depth = clip->depth;

	kept->depth = depth;
	Common::sort(children.begin(), children.end(), isLower);
	_changes++;
}

Transform Player::getGlobalTransform(const Clip &clip) const {
	Transform transform = clip.matrix;
	for (const Clip *parent = clip.parent; parent; parent = parent->parent)
		transform.concat(parent->matrix);
	return transform;
}

Transform Player::getPixelTransform(const Clip &clip) const {
	Transform transform = getGlobalTransform(clip);
	transform.concat(_toPixels);
	// Places are known by quarters
	transform.dx = Transform::roundTo(transform.dx / kTwips, 4);
	transform.dy = Transform::roundTo(transform.dy / kTwips, 4);
	return transform;
}

struct Bounds {
	void add(const Common::Rect32 &area, const Transform &transform) {
		const Common::Point32 corners[] = { Common::Point32(area.left, area.top), Common::Point32(area.right, area.top), Common::Point32(area.left, area.bottom), Common::Point32(area.right, area.bottom) };
		for (auto &corner : corners) {
			const Common::Point32 point = transform.apply(corner, 0x3ffffff);
			rect = hasPoints ? Common::Rect32(MIN(rect.left, point.x), MIN(rect.top, point.y), MAX(rect.right, point.x), MAX(rect.bottom, point.y)) : Common::Rect32(point.x, point.y, point.x, point.y);
			hasPoints = true;
		}
	}

	void add(const Clip &clip, const Transform &transform) {
		if (hasScrolling && clip.scrollRect) {
			add(Common::Rect32(clip.scrollRect->width(), clip.scrollRect->height()), transform);
			return;
		}

		if (clip.character && clip.character->canBeDrawn())
			add(hasLines || clip.character->shape.edgeBounds.isEmpty() ? clip.character->shape.bounds : clip.character->shape.edgeBounds, transform);
		if (clip.text)
			add(clip.text->getBounds(), transform);
		if (clip.drawing && clip.drawing->hasBounds)
			add(hasLines ? clip.drawing->shape.bounds : clip.drawing->edgeBounds, transform);

		for (auto &child : clip.children) {
			Transform own = child->matrix;
			own.concat(transform);
			add(*child, own);
		}
	}

	Common::Rect32 rect;
	bool hasPoints = false;
	bool hasLines = true;
	bool hasScrolling = false;	// Only what is shown
};

// The tab key goes to the lowest one first, mostly from the top to the bottom
int Player::getTabWeight(const Clip &clip) const {
	const Transform transform = getGlobalTransform(clip);
	Bounds bounds;
	if (clip.character && clip.character->type == Character::kButton) {
		for (auto &part : clip.character->parts) {
			if (!(part.states & kButtonHitArea) || !part.placement.character)
				continue;

			Transform area = part.placement.matrix;
			area.concat(transform);
			bounds.add(part.placement.character->shape.bounds, area);
		}
	} else {
		bounds.add(clip, transform);
	}

	return bounds.rect.left / 3 + bounds.rect.top * 2;
}

Common::Rect32 Player::getClipBounds(const Clip &clip, const Transform &transform, bool hasLines) const {
	Bounds bounds;
	bounds.hasLines = hasLines;
	Transform place = transform;
	place.isFlash8 = _movie->isFlash8();
	bounds.add(clip, place);
	return bounds.rect;
}

bool Player::isClipAt(const Common::SharedPtr<Clip> &clip, const Common::Point32 &place) {
	// One pixel is enough, it begins at this place
	const double scale = 4.0 / kTwips;
	Transform transform = clip->parent ? getGlobalTransform(*clip->parent) : Transform(), toPixel(scale, 0, 0, scale);
	toPixel.dx = -place.x * scale;
	toPixel.dy = -place.y * scale;
	transform.concat(toPixel);

	Raster raster(1, 1, 4);
	Common::SharedPtr<Clip> hit;
	return hitClip(raster, clip, transform, 0, 0, false, hit);
}

// The variable of a text: a path with dots, or with slashes and a colon
void Player::bindText(const Common::SharedPtr<Clip> &clip, bool isNew) {
	const Common::String &path = clip->text->_style.variable;
	clip->textTarget.reset();
	if (path.empty())
		return;
	if (Common::find(_textFields.begin(), _textFields.end(), clip) == _textFields.end())
		_textFields.push_back(clip);

	const uint32 end = path.findLastOf(".:");
	const Common::SharedPtr<Clip> timeline = getTimeline(*clip);
	const Common::SharedPtr<Clip> target = end == Common::String::npos ? timeline : findClip(timeline, path.substr(0, MAX<uint32>(end, 1)));
	if (!target)
		return;

	clip->textTarget = target;
	clip->textVariable = path.substr(end == Common::String::npos ? 0 : end + 1);
	Script &script = getScript();
	if (script.has(script.getClipObject(target), clip->textVariable))
		changeVariable(target, clip->textVariable);
	else if (isNew)
		sendTextToVariable(clip);
}

void Player::changeVariable(const Common::SharedPtr<Clip> &clip, const Common::String &name) {
	for (uint i = 0; i < _textFields.size(); i++) {
		const Common::SharedPtr<Clip> field = _textFields[i];
		if (field->isRemoved) {
			_textFields.remove_at(i--);
			continue;
		}

		if (field->textTarget != clip || !Script::compareNames(field->textVariable, name, _script->isExact()))
			continue;

		const Common::U32String text = decodeText(_script->_version, _script->toString(_script->get(_script->getClipObject(clip), name)));
		if (field->text->_style.isHTML)
			field->text->setHTML(text);
		else
			field->text->setText(text);

		_changes++;
	}
}

void Player::sendTextToVariable(const Common::SharedPtr<Clip> &clip) {
	if (!clip->textTarget)
		return;
	const Common::SharedPtr<Clip> target = clip->textTarget;
	const Common::U32String text = clip->text->_style.isHTML ? clip->text->getHTML() : clip->text->getText();
	clip->textTarget.reset();	// It knows already
	_script->set(_script->getClipObject(target), clip->textVariable, encodeText(_script->_version, text));
	clip->textTarget = target;
}

// The path can also be a name in this sprite
Common::SharedPtr<Clip> Player::findText(const Common::SharedPtr<Clip> &from, const Common::String &path) {
	const uint32 end = path.findLastOf(".:");
	const Common::SharedPtr<Clip> target = end == Common::String::npos ? from : findClip(from, path.substr(0, MAX<uint32>(end, 1)));
	const Common::String name = path.substr(end == Common::String::npos ? 0 : end + 1);
	for (auto &field : _textFields)
		if (!field->isRemoved && target && field->textTarget == target && Script::compareNames(field->textVariable, name, _script->isExact()))
			return field;
	return Common::SharedPtr<Clip>();
}

void Player::startDrag(const Common::SharedPtr<Clip> &clip, bool isCentered, const Common::Rect32 *limits) {
	_dragged = clip;
	const Common::Point32 mouse = clip->parent ? getMouse(*clip->parent) : _mouse;
	_dragOffset = isCentered ? Common::Point32() : Common::Point32(clip->matrix.x - mouse.x, clip->matrix.y - mouse.y);
	_isDragLimited = limits != nullptr;
	if (limits)
		_dragLimits = *limits;
	moveDragged();
}

void Player::moveDragged() {
	if (!_dragged || _dragged->isRemoved)
		return;

	const Common::Point32 mouse = _dragged->parent ? getMouse(*_dragged->parent) : _mouse;
	Common::Point32 place(mouse.x + _dragOffset.x, mouse.y + _dragOffset.y);
	if (_isDragLimited) {
		place.x = CLIP(place.x, _dragLimits.left, _dragLimits.right);
		place.y = CLIP(place.y, _dragLimits.top, _dragLimits.bottom);
	}

	_dragged->matrix.x = place.x;
	_dragged->matrix.y = place.y;
	_dragged->isScripted = true;
	_changes++;
}

// shortcut: only those of this sprite, others are also silent in the original
void Player::stopSounds() {
	if (_sounds)
		_sounds->stop();
}

uint Player::startSound(const Character &sound, double offset, int loops, TargetObject *object) {
	if (!_sounds || _isMuted)
		return 0;

	SoundStart start;
	start.sound = &sound.sound;
	start.start = (uint32)CLIP<double>(offset * 44100, 0, 0x7fffffff);
	start.loops = loops;
	const uint number = _sounds->start(start, object->clip);
	Common::Array<TargetObject *> &playing = _script->_playingSounds;
	if (number && Common::find(playing.begin(), playing.end(), object) == playing.end())
		playing.push_back(object);

	return number;
}

void Player::openLink(const Common::String &url, const Common::String &window) {
	_links.push_back(url);
	_links.push_back(window);
}

uint32 Player::getTime() const {
	return g_system->getMillis() - _startTime;
}

Common::Rect32 Player::makeRect(double left, double top, double right, double bottom) {
	const int sides[] = { limitPlace(left * kTwips, 0x3ffffff), limitPlace(top * kTwips, 0x3ffffff), limitPlace(right * kTwips, 0x3ffffff), limitPlace(bottom * kTwips, 0x3ffffff) };
	return Common::Rect32(MIN(sides[0], sides[2]), MIN(sides[1], sides[3]), MAX(sides[0], sides[2]), MAX(sides[1], sides[3]));
}

// Numbers between those of two shapes, ratio is a part of 65536
static uint32 mixColors(uint32 from, uint32 to, uint16 ratio) {
	uint32 color = 0;
	for (int shift = 24; shift >= 0; shift -= 8) {
		const int first = from >> shift & 0xff, second = to >> shift & 0xff;
		color = color << 8 | (first + multiplyFixed(second - first, ratio));
	}
	return color;
}

static Common::Point32 mixPoints(const Common::Point32 &from, const Common::Point32 &to, uint16 ratio) {
	return Common::Point32(from.x + multiplyFixed(to.x - from.x, ratio), from.y + multiplyFixed(to.y - from.y, ratio));
}

static double mixFactors(double from, double to, uint16 ratio) {
	return from + Transform::roundTo((to - from) * ratio / 65536);
}

static Common::SWFFillStyle mixFills(const Common::SWFFillStyle &from, const Common::SWFFillStyle &to, uint16 ratio) {
	Common::SWFFillStyle style = from;
	style.color = mixColors(from.color, to.color, ratio);
	style.focus = mixFactors(from.focus, to.focus, ratio);

	for (uint i = 0; i < style.stops.size(); i++) {
		style.stops[i].ratio = from.stops[i].ratio + multiplyFixed(to.stops[i].ratio - from.stops[i].ratio, ratio);
		style.stops[i].color = mixColors(from.stops[i].color, to.stops[i].color, ratio);
	}

	if (style.isGradient()) {	// The original leaves bitmaps where they are
		const Common::SWFMatrix &a = from.matrix, &b = to.matrix;
		style.matrix.scaleX = mixFactors(a.scaleX, b.scaleX, ratio);
		style.matrix.scaleY = mixFactors(a.scaleY, b.scaleY, ratio);
		style.matrix.skewX = mixFactors(a.skewX, b.skewX, ratio);
		style.matrix.skewY = mixFactors(a.skewY, b.skewY, ratio);
		style.matrix.x = a.x + multiplyFixed(b.x - a.x, ratio);
		style.matrix.y = a.y + multiplyFixed(b.y - a.y, ratio);
	}

	return style;
}

uint Player::addFill(Raster &raster, const Common::SWFFillStyle &style, const Transform &transform, const ColorTransform &colors, const Drawing *drawing) {
	if (style.isGradient())
		return raster.addGradient(style, transform, colors);

	if (style.isBitmap() && drawing) {
		const Bitmap &source = *drawing->bitmaps[style.bitmapId];
		return source.width ? raster.addBitmap(source, style, transform, colors, true) : raster.addColor(0);
	}

	const Bitmap *bitmap = style.isBitmap() ? _drawnMovie->findBitmap(style.bitmapId) : nullptr;
	if (bitmap)
		return raster.addBitmap(*bitmap, style, transform, colors, raster._isFlash8 ? _drawnMovie->_version != Movie::kPictureVersion : getMovie()._frames.size() == 1);	// Others have no time for it

	return raster.addColor(style.isBitmap() ? 0xffff0000 : colors.apply(style.color));	// The original shows missing ones in red
}

// Some lines keep their width in one or both directions
static int getThickness(const Transform &transform, const Transform &view, int flags, int width) {
	const bool isFixedX = flags & Common::SWFLineStyle::kNoHorizontalScale, isFixedY = flags & Common::SWFLineStyle::kNoVerticalScale;
	if (isFixedX && isFixedY)
		return view.getThickness(width);
	if (!isFixedX && !isFixedY)
		return transform.getThickness(width);
	const double scale = isFixedX ? hypot(transform.xy, transform.yy) : hypot(transform.xx, transform.yx);
	return Transform(scale, 0, 0, scale).getThickness(width);
}

Common::Point32 ScalingGrid::apply(const Common::Point32 &place) const {
	auto move = [](int point, int from, int start, int end, int to, double scale) {
		// If there is no room between them the corners get smaller, too
		const double before = start - from, after = to - end, whole = scale * (to - from), edges = MIN(whole / MAX(before + after, 1.0), 1.0);
		double result = (point - from) * edges;
		if (point >= end)
			result = whole - (to - point) * edges;
		else if (point > start)
			result = before * edges + (point - start) * (whole - (before + after) * edges) / (end - start);

		return (int)floor(from + result / scale + 0.5);
	};

	return Common::Point32(move(place.x, bounds.left, inner.left, inner.right, bounds.right, scaleX), move(place.y, bounds.top, inner.top, inner.bottom, bounds.bottom, scaleY));
}

ShapeSegment ScalingGrid::apply(const ShapeSegment &segment) const {
	const ShapeSegment own = toClip.apply(segment), moved = makeSegment(apply(own.from), apply(own.control), apply(own.to), own.isLine);
	return toClip.getInverse().apply(moved);
}

void Player::drawShape(Raster &raster, const Common::SWFShape &shape, const Common::SWFShape *endShape, uint16 ratio, const Transform &transform, const ColorTransform &colors, uint mask, const Drawing *drawing) {
	Common::Array<ShapeSegment> ends;
	for (uint i = 0; endShape && i < endShape->layers[0].paths.size(); i++) {
		const Common::SWFPath &path = endShape->layers[0].paths[i];
		Common::Point32 from = path.from;
		for (auto &edge : path.edges) {
			ends.push_back(transform.apply(makeSegment(from, edge.control, edge.to, !edge.isCurve)));
			from = edge.to;
		}
	}

	Transform ofLines = transform;
	if (_grid) {
		ofLines.xx /= _grid->scaleX;
		ofLines.yx /= _grid->scaleX;
		ofLines.xy /= _grid->scaleY;
		ofLines.yy /= _grid->scaleY;
	}

	uint edges = 0;
	for (auto &layer : shape.layers) {
		Common::Array<uint> fills(1), lines(1);
		Common::Array<int> widths(1);
		for (uint i = 0; i < layer.fills.size(); i++)
			fills.push_back(mask ? mask : addFill(raster, endShape ? mixFills(layer.fills[i], endShape->layers[0].fills[i], ratio) : layer.fills[i], transform, colors, drawing));

		for (uint i = 0; i < layer.lines.size(); i++) {
			const Common::SWFLineStyle &from = layer.lines[i], &to = endShape ? endShape->layers[0].lines[i] : from;
			const int width = from.width + multiplyFixed(to.width - from.width, ratio);
			const int fixed = Common::SWFLineStyle::kNoHorizontalScale | Common::SWFLineStyle::kNoVerticalScale;
			widths.push_back(endShape && (from.flags & fixed) == fixed ? _view.getThickness(width * 5 / 4) : getThickness(ofLines, _view, from.flags, width));	// Such lines are too thick in the original
			const bool isShown = !mask && (!endShape || widths.back());
			lines.push_back(!isShown ? 0 : from.hasFill ? addFill(raster, endShape ? mixFills(from.fill, to.fill, ratio) : from.fill, transform, colors) : raster.addColor(colors.apply(mixColors(from.color, to.color, ratio))));
		}

		ShapeCurve stroke;
		uint strokeLine = 0;
		Common::Point32 strokeEnd;
		for (auto &path : layer.paths) {
			if (stroke.size() && (path.line != strokeLine || path.from != strokeEnd)) {
				raster.addStroke(stroke, widths[strokeLine], lines[strokeLine], layer.lines[strokeLine - 1]);
				stroke.clear();
			}

			strokeLine = path.line < lines.size() ? path.line : 0;
			const uint fill0 = path.fill0 < fills.size() ? fills[path.fill0] : 0, fill1 = path.fill1 < fills.size() ? fills[path.fill1] : 0;
			Common::Point32 from = path.from;
			for (auto &edge : path.edges) {
				const ShapeSegment source = makeSegment(from, edge.control, edge.to, !edge.isCurve);
				ShapeSegment segment = transform.apply(_grid ? _grid->apply(source) : source);
				if (edges < ends.size()) {
					const ShapeSegment &end = ends[edges++];
					segment = makeSegment(mixPoints(segment.from, end.from, ratio), mixPoints(segment.control, end.control, ratio),
						mixPoints(segment.to, end.to, ratio), segment.isLine && end.isLine);
				}

				if (fill0 || fill1)
					raster.addEdge(segment, fill0 ? fill0 : fill1, fill0 ? fill1 : 0);
				if (strokeLine && lines[strokeLine])
					stroke.push_back(segment);
				from = edge.to;
			}

			strokeEnd = from;
		}

		if (stroke.size())
			raster.addStroke(stroke, widths[strokeLine], lines[strokeLine], layer.lines[strokeLine - 1]);
	}
}

void Player::drawText(Raster &raster, const Common::Array<TextRun> &runs, const AntiAlias &style, const Transform &own, const ColorTransform &colors, uint mask) {
	const bool isSoft = style.isSoft && raster._isFlash8 && !mask;
	uint paint = mask;
	uint32 color = 0;
	for (auto &run : runs) {
		if (run.hasNewColor && !mask) {
			color = run.color;
			paint = raster.addColor(colors.apply(color));
		}

		if (!run.font || !paint)
			continue;

		const double scale = (double)run.height * run.font->glyphUnit / run.font->glyphHeight;
		Transform place(scale, 0, 0, scale);
		place.dx = run.place.x;
		place.dy = run.place.y;

		for (auto &glyph : run.glyphs) {
			Transform toPicture = place;
			toPicture.concat(own);

			const Common::Point32 letterPlace((int)place.dx, (int)place.dy);
			place.dx += glyph.width;
			if (glyph.index >= run.font->glyphs.size())
				continue;
			if (isSoft && raster.addSoftLetter(run.font->glyphs[glyph.index], run.font->glyphHeight, run.height, letterPlace, own, style, run.font->weight, colors.apply(color)))
				continue;

			for (auto &path : run.font->glyphs[glyph.index].layers[0].paths) {
				Common::Point32 from = path.from;
				for (auto &edge : path.edges) {
					if ((path.fill0 != 0) != (path.fill1 != 0))
						raster.addGlyphEdge(toPicture.apply(makeSegment(from, edge.control, edge.to, !edge.isCurve), run.font->glyphUnit), paint);
					from = edge.to;
				}
			}
		}
	}
}

void Player::drawCharacter(Raster &raster, const Character &character, uint16 ratio, const Transform &transform, const ColorTransform &colors, uint mask) {
	if (character.type == Character::kText) {
		Transform own = character.textMatrix;
		own.concat(transform);
		drawText(raster, character.runs, character.editText.antiAlias, own, colors, mask);
	} else if (character.canBeDrawn())
		drawShape(raster, character.shape, character.type == Character::kMorphShape ? &character.endShape : nullptr, ratio, transform, colors, mask);
}

static void addRect(Raster &raster, const Common::Rect32 &rect, const Transform &transform, uint paint, bool isLine) {
	const Common::Point32 corners[] = { Common::Point32(rect.left, rect.top), Common::Point32(rect.left, rect.bottom), Common::Point32(rect.right, rect.bottom), Common::Point32(rect.right, rect.top) };
	ShapeCurve line;
	for (int i = 0; i < 4; i++) {
		line.push_back(transform.apply(makeSegment(corners[i], corners[i], corners[(i + 1) % 4], true)));
		if (!isLine)
			raster.addEdge(line.back(), paint);
	}

	if (isLine)
		raster.addStroke(line, transform.getThickness(1), paint);
}

void Player::drawTextField(Raster &raster, TextField &field, bool hasFocus, const Transform &transform, const ColorTransform &colors, uint mask) {
	const EditText &style = field._style;
	AntiAlias antiAlias = style.antiAlias;
	antiAlias.isSoft &= style.hasOutlines;
	const Common::Rect32 bounds = field.getBounds();
	if (style.hasBackground)
		addRect(raster, bounds, transform, mask ? mask : raster.addColor(colors.apply(style.backgroundColor)), false);
	if (style.hasBorder && !mask)
		addRect(raster, bounds, transform, raster.addColor(colors.apply(style.borderColor)), true);

	Transform own;
	own.dx = field.getOffset().x;
	own.dy = field.getOffset().y;
	own.concat(transform);
	const bool isCut = !mask && (field.getTextWidth() + 2 * TextField::kMargin > bounds.width() || field.getTextHeight() + 2 * TextField::kMargin > bounds.height());
	const uint outerMask = raster.getMask(), ownMask = isCut ? raster.addMask() : 0;

	if (isCut) {
		Common::Rect32 inner = bounds;
		if (g_director->getVersion() >= 1100)
			inner.grow(-TextField::kMargin);
		addRect(raster, inner, transform, ownMask, false);
		raster.setMask(ownMask);
	}

	drawText(raster, field.getVisibleRuns(), antiAlias, own, colors, mask);
	const Common::Array<Common::Rect32> areas = hasFocus && !mask ? field.getSelection() : Common::Array<Common::Rect32>();
	if (field._anchor != field._caret && !areas.empty()) {
		// White on black
		const uint fieldMask = raster.getMask(), selected = raster.addMask();
		for (auto &area : areas)
			addRect(raster, area, own, selected, false);

		raster.setMask(selected);
		addRect(raster, bounds, transform, raster.addColor(0xff000000), false);
		Common::Array<TextRun> runs = field.getVisibleRuns();
		for (auto &run : runs)
			run.color = 0xffffffff;

		drawText(raster, runs, antiAlias, own, ColorTransform(), 0);
		raster.setMask(fieldMask);
	} else if (!areas.empty() && style.isInput) {
		// It blinks in the original, but without any rhythm
		const Common::Point32 top(areas[0].left, areas[0].top), bottom(areas[0].left, areas[0].bottom);
		ShapeCurve line;
		line.push_back(own.apply(makeSegment(top, top, bottom, true)));
		raster.addStroke(line, own.getThickness(1), raster.addColor(colors.apply(field.getFormat(field._caret).color)));
	}

	raster.setMask(outerMask);
}

// Without its children
void Player::drawContent(Raster &raster, const Clip &clip, const Transform &transform, const ColorTransform &colors, uint mask) {
	_drawnMovie = &getMovie(clip);
	if (clip.character)
		drawCharacter(raster, *clip.character, clip.ratio, transform, colors, mask);
	if (clip.drawing)
		drawShape(raster, clip.drawing->shape, nullptr, 0, transform, colors, mask, clip.drawing.get());
	if (clip.text)
		drawTextField(raster, *clip.text, &clip == _focus.get(), transform, colors, mask);
}

// The area of all pixels which a clip can touch, or a bit more
Common::Rect Player::getPixelArea(const Clip &clip, const Transform &own, int scale, const Common::Rect &limits) const {
	Bounds bounds;
	bounds.hasScrolling = true;
	bounds.add(clip, own);
	const Common::Rect32 &rect = bounds.rect;
	return Common::Rect(CLIP<int>(floor((double)rect.left / scale), limits.left, limits.right), CLIP<int>(floor((double)rect.top / scale), limits.top, limits.bottom),
		CLIP<int>(floor((double)rect.right / scale) + 1, limits.left, limits.right), CLIP<int>(floor((double)rect.bottom / scale) + 1, limits.top, limits.bottom));
}

// With a mask it is no picture, but the place where the others are seen
void Player::drawClip(Raster &raster, const Clip &clip, const Transform &transform, ColorTransform colors, uint mask) {
	if (!mask && (!clip.isVisible || clip.isMask))
		return;

	colors.concat(clip.colors);
	Transform own = clip.matrix;
	own.concat(transform);
	if (mask) {
		drawContents(raster, clip, own, colors, mask);
		return;
	}

	if ((clip.blendMode == kBlendAlpha || clip.blendMode == kBlendErase) && !raster.isInLayer())	// These need a layer around them
		return;

	if (clip.drawing && clip.drawing->snapping) {
		const int scale = raster.getScale();
		const double size = (double)scale / kTwips;
		if (clip.drawing->snapping == Drawing::kAlwaysSnap || (fabs(own.xx - size) < size / 1000 && fabs(own.yy - size) < size / 1000 && !own.xy && !own.yx)) {
			own.dx = floor(own.dx / scale + 0.5) * scale;
			own.dy = floor(own.dy / scale + 0.5) * scale;
		}
	}

	if (clip.isCached || !clip.filters.empty())
		drawLayer(raster, clip, own, colors, clip.blendMode);
	else
		drawPlainClip(raster, clip, own, colors, clip.blendMode, false);
}

void Player::drawPlainClip(Raster &raster, const Clip &clip, Transform own, const ColorTransform &colors, int blendMode, bool isLayer) {
	const uint outerMask = raster.getMask();

	if (clip.mask && !clip.mask->isRemoved && clip.mask->parent && !clip.background) {	// The original ignores it if there is a background
		const uint ownMask = raster.addMask();
		Transform toPicture = getGlobalTransform(*clip.mask->parent);
		toPicture.concat(_view);
		drawClip(raster, *clip.mask, toPicture, ColorTransform(), ownMask);
		raster.setMask(ownMask);
	}

	const Common::Rect area = clip.background ? getPixelArea(clip, own, raster.getScale(), Common::Rect(raster.getWidth(), raster.getHeight())) : Common::Rect();
	if (clip.scrollRect) {
		const Common::Rect32 &rect = *clip.scrollRect;
		if (!isLayer) {		// That ends where the area does
			const uint ownMask = raster.addMask();
			addRect(raster, Common::Rect32(rect.width(), rect.height()), own, ownMask, false);
			raster.setMask(ownMask);
		}

		Transform moved;
		moved.dx = -rect.left;
		moved.dy = -rect.top;
		moved.concat(own);
		own = moved;
	}

	if (clip.background && !clip.mask && !own.xy && !own.yx)
		addRect(raster, Common::Rect32(area.left, area.top, area.right, area.bottom), Transform(raster.getScale(), 0, 0, raster.getScale()), raster.addColor(clip.background), false);
	const bool isBlended = !isLayer && blendMode > kBlendNormal, isGroup = isBlended && !clip.children.empty();
	if (isBlended)
		raster.beginGroup(blendMode, isGroup ? colors : ColorTransform());

	drawContents(raster, clip, own, isGroup ? ColorTransform() : colors, 0);
	if (isBlended)
		raster.endGroup();
	raster.setMask(outerMask);
}

void Player::drawContents(Raster &raster, const Clip &clip, const Transform &own, const ColorTransform &colors, uint mask) {
	const ScalingGrid *outerGrid = _grid;
	ScalingGrid grid;
	bool hasGrid = false;

	if (clip.canHaveObject()) {		// The shapes on its timeline keep the grid
		const double scaleX = clip.matrix.scaleX, scaleY = clip.matrix.scaleY;
		if (clip.scale9Grid && clip.frames && !clip.matrix.skewX && !clip.matrix.skewY && scaleX > 0 && scaleY > 0) {
			Bounds bounds;		// Of the shapes which can change. Their own matrix does not count
			if (clip.drawing && clip.drawing->hasBounds)
				bounds.add(clip.drawing->shape.bounds, Transform());
			for (auto &child : clip.children)
				if (child->character && (child->character->type == Character::kShape || child->character->type == Character::kMorphShape))
					bounds.add(child->character->shape.bounds, Transform());

			grid.bounds = bounds.rect;
			grid.inner = *clip.scale9Grid;
			grid.scaleX = scaleX;
			grid.scaleY = scaleY;
			Common::Rect32 room = grid.bounds;
			room.grow(-1);
			hasGrid = !grid.inner.isEmpty() && room.contains(grid.inner);
		}

		_grid = hasGrid ? &grid : nullptr;
	}

	drawContent(raster, clip, own, colors, mask);

	for (uint i = 0; i < clip.children.size();) {
		const Clip &child = *clip.children[i];
		_grid = hasGrid && !child.canHaveObject() ? &grid : nullptr;
		grid.toClip = child.matrix;

		if (mask) {
			drawClip(raster, child, own, colors, mask);
			i++;
		} else {
			i = drawChild(raster, clip, i, own, colors);
		}
	}

	_grid = outerGrid;
}

// Draws it as a picture of its own, changes that and puts it into the other one
void Player::drawLayer(Raster &raster, const Clip &clip, const Transform &transform, const ColorTransform &colors, int blendMode) {
	const int scale = raster.getScale();
	const double toPixels = (double)kTwips / scale, scaleX = hypot(_view.xx, _view.yx) * toPixels, scaleY = hypot(_view.xy, _view.yy) * toPixels;
	Common::Rect visible(raster.getWidth(), raster.getHeight());
	for (auto &filter : clip.filters) {
		// What is outside can have a shadow inside
		const Common::Rect grown = growRect(filter, visible, scaleX, scaleY);
		const int x = MAX(-grown.left, grown.right - visible.right), y = MAX(-grown.top, grown.bottom - visible.bottom);
		visible.grow(MAX(MAX(x, y), 0));
	}

	Transform own = transform;
	const Common::Rect area = getPixelArea(clip, own, scale, visible);
	if (area.isEmpty())
		return;

	Raster layer(area.width(), area.height(), scale);
	layer._isLayer = true;
	layer._isFlash8 = raster._isFlash8;
	layer._isForScript = raster._isForScript;

	const Transform view = _view;
	_view.dx -= area.left * scale;
	_view.dy -= area.top * scale;
	own.dx -= area.left * scale;
	own.dy -= area.top * scale;
	drawPlainClip(layer, clip, own, ColorTransform(), kBlendNormal, true);
	_view = view;

	Common::SharedPtr<Bitmap> bitmap(new Bitmap());
	layer.drawLayer(*bitmap);
	Common::Point32 place(area.left, area.top);
	const int kMaxSize = 2880;
	for (auto &filter : clip.filters) {
		const Common::Rect grown = growRect(filter, Common::Rect(bitmap->width, bitmap->height), scaleX, scaleY);
		if (grown.width() > kMaxSize || grown.height() > kMaxSize)
			continue;

		applyFilter(filter, *bitmap, grown, *bitmap, scaleX, scaleY);
		place += Common::Point32(grown.left, grown.top);
	}

	raster.addLayer(bitmap, place, colors, blendMode);
}

// Draws one child, together with those which it masks. Returns the next one
uint Player::drawChild(Raster &raster, const Clip &parent, uint index, const Transform &transform, const ColorTransform &colors) {
	const Clip &child = *parent.children[index++];
	if (!child.maskDepth) {
		drawClip(raster, child, transform, colors);
		return index;
	}

	// The first players only had shapes and texts as masks
	if (!child.character->canBeDrawn() && g_director->getVersion() < 900)
		return index;

	const uint outerMask = raster.getMask(), mask = raster.addMask();
	raster.setMask(mask);
	while (index < parent.children.size() && parent.children[index]->depth <= child.maskDepth)
		index = drawChild(raster, parent, index, transform, colors);
	raster.setMask(outerMask);
	drawClip(raster, child, transform, colors, mask);

	return index;
}

// The last one which is hit covers the others. A clip on its way with a mask is only reached through that
bool Player::hitClip(Raster &raster, const Common::SharedPtr<Clip> &clip, Transform transform, int x, int y, bool isForButtons, Common::SharedPtr<Clip> &hit) {
	Transform own = clip->matrix;
	own.concat(transform);
	const ColorTransform colors;
	if (!isForButtons) {
		drawContent(raster, *clip, own, colors, 0);
		if (raster.takeHit(x, y))
			hit = clip;
	} else if (!clip->isVisible) {
		return hit;
	} else if (isButton(*clip) && clip->frames) {
		// What is in it hears nothing of the mouse
		const Common::SharedPtr<Clip> other = clip->object ? _script->toClip(_script->get(clip->object, "hitArea")) : Common::SharedPtr<Clip>();
		Transform toPicture = other && other->parent ? getGlobalTransform(*other->parent) : Transform();
		toPicture.concat(_view);

		Common::SharedPtr<Clip> part;
		if (other ? hitClip(raster, other, toPicture, x, y, false, part) : hitClip(raster, clip, transform, x, y, false, part))
			hit = clip;

		return hit;
	} else if (clip->text) {
		// Those which cannot be selected let the buttons below them through
		if (clip->text->_style.isSelectable && clip->text->getBounds().contains(own.getInverse().apply(Common::Point32(x, y), 0x3ffffff)))
			hit = clip;
	} else if (clip->character && isButton(*clip)) {
		_drawnMovie = &getMovie(*clip);

		for (auto &part : clip->character->parts) {
			if (!(part.states & kButtonHitArea) || !part.placement.character)
				continue;

			Transform area = part.placement.matrix;
			area.concat(own);
			drawCharacter(raster, *part.placement.character, 0, area, colors, 0);

			if (raster.takeHit(x, y)) {
				hit = clip;
				break;
			}
		}
	}

	for (uint i = 0; i < clip->children.size();) {
		const Clip &child = *clip->children[i];
		if (!child.maskDepth) {
			hitClip(raster, clip->children[i++], own, x, y, isForButtons, hit);
			continue;
		}

		Transform mask = child.matrix;
		mask.concat(own);

		drawContent(raster, child, mask, colors, 0);
		i++;
		if (!raster.takeHit(x, y))
			while (i < clip->children.size() && clip->children[i]->depth <= child.maskDepth)
				i++;
	}

	return hit;
}

Common::SharedPtr<Clip> Player::findButton(Raster &raster, const Transform &transform, int x, int y) {
	Common::SharedPtr<Clip> hit;
	_view = transform;
	for (auto &level : getLevels())
		hitClip(raster, level, transform, x, y, true, hit);
	return hit;
}

bool Player::isHit(Raster &raster, const Transform &transform, int x, int y) {
	Common::SharedPtr<Clip> hit;
	_view = transform;
	for (auto &level : getLevels())
		hitClip(raster, level, transform, x, y, false, hit);
	return hit;
}

void Player::drawInto(Bitmap &bitmap, const Clip *clip, const Bitmap *other, const Common::SWFMatrix &matrix, const ColorTransform &colors, int blendMode, const Common::Rect32 *area, bool isSmooth) {
	if (other && (blendMode == kBlendAlpha || blendMode == kBlendErase))	// The original only does that with clips
		return;

	const int kScale = 4;
	Raster raster(bitmap.width, bitmap.height, kScale);
	raster._isFlash8 = raster._isForScript = true;
	const Common::SharedPtr<Bitmap> below(new Bitmap(bitmap)), source(other ? new Bitmap(*other) : nullptr);
	raster.addLayer(below, Common::Point32(), ColorTransform(), kBlendNormal);

	Transform toPoints((double)kScale / kTwips, 0, 0, (double)kScale / kTwips);
	toPoints.isFlash8 = true;
	const Transform view = _view;

	if (area) {
		const uint mask = raster.addMask();
		addRect(raster, Common::Rect32(area->left * kTwips, area->top * kTwips, area->right * kTwips, area->bottom * kTwips), toPoints, mask, false);
		raster.setMask(mask);
	}

	Transform own = matrix;
	own.concat(toPoints);
	own.dx = floor(matrix.x * toPoints.xx + 0.001);
	own.dy = floor(matrix.y * toPoints.yy + 0.001);
	_view = toPoints;
	const bool isBlended = blendMode > kBlendNormal;
	if (isBlended)
		raster.beginGroup(blendMode);

	if (source) {
		Common::SWFFillStyle style;
		style.type = isSmooth ? Common::SWFFillStyle::kClippedBitmap : Common::SWFFillStyle::kClippedHardBitmap;
		style.matrix.scaleX = style.matrix.scaleY = kTwips;
		addRect(raster, Common::Rect32(source->width * kTwips, source->height * kTwips), own, raster.addBitmap(*source, style, own, colors, isSmooth), false);
	} else if (clip->isCached || !clip->filters.empty()) {
		drawLayer(raster, *clip, own, colors, kBlendNormal);
	} else {
		drawPlainClip(raster, *clip, own, colors, kBlendNormal, false);
	}

	if (isBlended)
		raster.endGroup();
	_view = view;
	const bool hasAlpha = bitmap.hasAlpha;
	raster.drawLayer(bitmap);
	bitmap.hasAlpha = hasAlpha;
}

void Player::draw(Raster &raster, const Transform &transform, const ColorTransform &colors) {
	_view = transform;
	_view.isFlash8 = raster._isFlash8;
	for (auto &level : getLevels())
		drawClip(raster, *level, _view, colors);
}

} // End of namespace Flash

} // End of namespace Director
