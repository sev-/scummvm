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

#include "common/tokenizer.h"

#include "director/director.h"
#include "director/lingo/lingo.h"

namespace Director {

// The names which Lingo itself knows, in its spelling. All names are in one table without regard to case, and the
// first use decides how they are written, so string(symbol("BACKCOLOR")) is "backcolor" in Director 6, and "backColor" in 8.
// Asked in 4.0.4 and 5.0.1 for Mac, and 6.0.0, 6.5, 7.0, 8.0, 8.5, 9.0, 10.1, 11.0, 11.5 and 12.0 for Windows
static const struct {
	int from, to;	// The first version, and the first one without it or with another spelling
	const char *names;
} symbolNames[] = {
	{ 400, 500,
		"FileIO " },
	{ 400, 700,
		"byFrame click clickStop closeDA fullColorPermit imageDirect mciWait noflush nosound noUpdate openDA playAccel "
		"playRect resource setCallBack whatfits " },
	{ 400, 800,
		"backcolor castmembers copyToClipBoard forecolor framesToHMS linesize multiSound pasteClipBoardInto pathName "
		"preLoad preLoadCast preLoadEventAbort rollOver sync unLoad unLoadCast xfactoryList " },
	{ 400, 1000,
		"titleVisible windowType " },
	{ 400, 9999,
		"abbr abbrev abbreviated abort abs activateWindow actor actorList add addAt addProp after alert ancestor and "
		"append atan backSpace beep beepOn before birth bitmap blend bold bottom button buttonStyle cast castNum castType "
		"center centerStage char chars charToNum checkBoxAccess checkBoxType checkMark clearGlobals clickLoc clickOn "
		"close closeResFile closeWindow closeXLib collectChangeRects colorDepth colorQD commandDown condense constrainH "
		"constraint constrainV contains continue controlDown controller cos count cpuHogTicks crop cursor date "
		"deactivateWindow delay delete deleteAll deleteAt deleteOne deleteProp depth digitalVideo directToStage do "
		"doEffects done dontPassEvent doubleClick down drawRect duplicate duration editableText else empty enabled end "
		"enter enterFrame erase exit exitFrame exitLock exp extend factory fadeIn fadeOut false field fileName filmLoop "
		"findEmpty findPos findPosNear fixStageSize float floatp floatPrecision forget frame frameLabel framePalette "
		"frameRate frameScript frameTempo freeBlock freeBytes getaProp getAt getLast getNthFileNameInFolder getOne getPos "
		"getProp getPropAt global go halt height hilite hitTest hmsToFrames idle if ilk immediate immediateSprite "
		"importFileInto in inflate ink inside installMenu instance integer integerp intersect intersects into italic item "
		"itemDelimiter items key keyCode keyDown keyDownScript keyUp keyUpScript label labelList last lastClick lastEvent "
		"lastFrame lastKey lastRoll left length line linearList lines list listp loaded loc locH locV log long loop "
		"machineType map marker max maxinteger mci mdescribe mdispose me memorysize menu menuItem menuItems menus method "
		"mget min mInstanceRespondsTo mMessageList mname mnew mod modal modified mouseCast mouseChar mouseDown "
		"mouseDownScript mouseH mouseHitTest mouseItem mouseLine mouseTrack mouseUp mouseUpScript mouseV mouseWord move "
		"moveableSprite moveToBack moveToFront moveWindow movie movieFileFreeSize movieFileSize movieName moviePath "
		"movieRate movieTime mPerform mput mRespondsTo name next not nothing number numToChar object objectp of off "
		"offset on open openResFile openWindow openXLib optionDown or outline palette param paramCount pass pattern pause "
		"pausedAtStart pauseState perFrameHook pi picture picturep plain play playFile point power preloadRam previous "
		"printFrom property propList puppet puppetPalette puppetSound puppetSprite puppetTempo puppetTransition "
		"purgePriority put quickTimePresent quit quote ramNeeded random randomSeed rect regPoint repeat restart result "
		"return right romanLingo saveMovie scoreColor script scriptNum scriptText searchCurrentFolder searchPath "
		"searchPaths selection selEnd selStart send sendAncestor set setaProp setAt setProp shadow shape shiftDown short "
		"showGlobals showLocals showResFile showXLib shutDown sin size sort sound soundBusy soundEnabled soundLevel "
		"sourceRect sprite spriteBox sqrt stage stageBottom stageColor stageLeft stageRight stageTop startMovie starts "
		"startTime startTimer stepFrame stepMovie stillDown stop stopMovie stopTime stretch string stringp super "
		"switchColorDepth symbol symbolp tab tan tell tempo text textAlign textFont textHeight textSize textStyle the "
		"then ticks time timeout timeoutKeydown timeoutLapsed timeoutLength timeoutMouse timeoutPlay timeoutScript timer "
		"title to top trace traceLoad traceLogFile trails transition true type underline union updateMovieEnabled "
		"updateRect updateStage value version video videoForWindowsPresent visibility visible void voidp volume when "
		"while width window windowList with within word words zoomBox " },
	{ 500, 800,
		"antiAlias deskTopRectList emulateMultiButtonMouse macPICT preLoadMode preLoadMovie winPALETTE winPICT winWAVE " },
	{ 500, 9999,
		"activeCast activeCastLib activeWindow adjust alignment appFileSpec authorMode autoTab beginRecording boolean "
		"border boxDropShadow boxType buttonType cancelIdleLoad case castCount castLib castLibNum castLibs changeArea "
		"channelCount charPosToLoc checkBox chunkSize clearFrame composite createName defaultColorDepth defaultPalette "
		"defaultStageRect deleteFrame digitalVideoTimeScale digitalVideoType dropShadow duplicateFrame editable "
		"editFocusSprite endRecording error fadeToBlack fadeToWhite fileio fileType filled finishIdleLoad fixed "
		"folderName font fontSize fontStyle frameSound1 frameSound2 frameTransition frontWindow grayscale "
		"idleHandlerPeriod idleLoadDone idleLoadMode idleLoadPeriod idleLoadTag idleReadChunkSize image insertFrame "
		"interface keyPressed limit lineCount lineHeight linePosToLocV locToCharPos locVToLinePos macColorTable macGWorld "
		"macSnd macTEStyles margin mask maskMember maxMember media member memberCount memberNum members messageLock "
		"metallic minMember moaHandle moaPixels moaSound moaTEStyles mode modifyName mouseEnter mouseLeave mouseSprite "
		"mouseStillDown mouseWithin music new normal ole organizationName otherwise oval pageHeight paletteFrames "
		"paletteMapping paletteOverTime paletteRef paletteSpeed paletteTransitionType parent pastels platform playing "
		"position preloadMember productName productVersion pushButton quickTime radioButton rainbow remapPalettes "
		"resizeWindow richText rightMouseDown rightMouseUp roundRect runMode sampleRate sampleSize save score "
		"scoreSelection scriptsEnabled scriptType scroll scrollByLine scrollByPage scrollTop serialNumber setTrackEnabled "
		"shapeType status systemMac systemWin systemWinDir4 textStyles textWrap timeCode timeScale track trackCount "
		"trackEnabled trackNextKeyTime trackNextSampleTime trackPreviousKeyTime trackPreviousSampleTime tracks "
		"trackStartTime trackStopTime trackText trackType transitionType unloadMember unloadMovie updateFrame updateLock "
		"userName vga videoForWindows vivid waitClick waitDigitalVideo waitSeconds waitSound winDIB windowPresent "
		"wordWrap xtra xtras zoomWindow " },
	{ 600, 650,
		"direction paletteIndex warpMode " },
	{ 600, 700,
		"SWA " },
	{ 600, 800,
		"CuePassed indexcolor IsPastCuePoint NTSC rgbcolor SetPref Sound1 Sound2 Sound3 Sound4 Sound5 Sound6 Sound7 "
		"Sound8 " },
	{ 600, 850,
		"cacheDocVerify netMime netTextResult " },
	{ 600, 1000,
		"startup " },
	{ 600, 9999,
		"alertHook applicationPath beginSprite browserName cacheSize call callAncestor clearCache comment cuePointNames "
		"cuePointTimes currentScript currentSpriteNum currentTime default downloadNetThing endSprite externalEvent "
		"externalParamCount externalParamName externalParamValue file format frameReady getBehaviorDescription "
		"getLatestNetID getNetText getPref getPropertyDescriptionList gotoNetMovie gotoNetPage graphic local mediaBusy "
		"mediaReady mostRecentCuePoint mouseMember mouseUpOutSide netAbort netDone netError netLastModDate netPresent "
		"netStatus netThrottleTicks preloadNetThing prepareFrame prepareMovie proxyServer range rowBytes "
		"runPropertyDialog safePlayer scriptInstanceList scriptStyles sendAllSprites sendSprite soundKeepDevice space "
		"spriteNum stopEvent tellStreamStatus testPointHook tweened url waitCuePoint " },
	{ 650, 700,
		"all Cancel CommandLine flush invertMask mouseLevel percentStreamed priority QuickTimeMedia scale state "
		"volumeLevel " },
	{ 650, 1000,
		"closeBox " },
	{ 650, 9999,
		"alphaInfo both flash icon minimize none path rotation sleep unknown " },
	{ 700, 800,
		"animgif autoHilite CastMemberProperties centerregpoint getErrorString " },
	{ 700, 850,
		"BreakConnection CheckNetMessages ConnectToNetServer GetNetAddressCookie GetNetErrorString GetNetMessage "
		"GetNetOutgoingBytes GetNumberWaitingNetMessages GetPeerConnectionList parseURL QTRegisterAccessKey "
		"QTUnregisterAccessKey SendNetMessage SetNetBufferLimits SetNetMessageHandler WaitForNetConnection " },
	{ 700, 9999,
		"activateApplication allowCustomCaching allowGraphicMenu allowSaveLocal allowTransportControl allowVolumeControl "
		"allowZooming alphaThreshold applicationName appMinimize bgColor bgStageColor bitAnd bitNot bitOr bitXor "
		"blendLevel blue color colorType commandLine copy cut day deactivateApplication dither doneParsing editableMedia "
		"endFrame environment fadeTo flipH flipV getBehaviorTooltip getContents getError getPixel getPropRef "
		"getStreamStatus globals green handler hexString ignoreWhitespace imlScrollBar index internetConnected "
		"keyboardFocusSprite lastChannel lineDirection localString locZ makeList mapMemberToStage mapStageToMember "
		"mediaFormat milliSeconds month mouseLoc movieAboutInfo movieCopyrightInfo movieXtraList offline online "
		"paletteIndex paragraph paragraphs parseString paste postNetText productBuildVersion quad quickTimeMedia red rgb "
		"scriptList setContents setContentsAfter setContentsBefore setPixel shockMachine shockMachineVersion skew "
		"soundDevice soundDeviceList soundMixMedia startFrame swa systemDate tempoScaleFactor thumbnail uiLanguage "
		"urlAdmin useAlpha useFastQuads vectorShape web216 xtraList year " },
	{ 800, 850,
		"getPlayList preLoadTime priority SoundChannel task taskList " },
	{ 800, 1000,
		"timeOutHandler timeOutList " },
	{ 800, 9999,
		"addPin animGif antialias autohilite backColor backgroundTransparent breakLoop castMemberProperties castMembers "
		"centerRegPoint collide command comments copyPixels copyToClipboard createMask createMatte creationDate cuePassed "
		"currentChannel darken darkest desktopRectList disableImagingTransformation draw editShortcutsEnabled elapsedTime "
		"emulateMultibuttonMouse enableInkmodeLimitations endTime extractAlpha fill flushInputEvents foreColor "
		"framesToHms ghost gif granularity handlers helpTopic imageCompression imageQuality indexColor inlineImeEnabled "
		"isBusy isOKToAttach isPastCuePoint itemDescriptionList jpeg lighten lightest lineSize linkAs linked loopCount "
		"loopEndTime loopsRemaining loopStartTime macPict markerlist maskImage maskOffset matte modifiedBy modifiedDate "
		"movieFileVersion movieImageCompression movieImageQuality movieSetting multisound notCopy notGhost notify "
		"notReverse notTransparent ntsc osLanguage pan pasteClipboardInto pathname period persistent playNext pointToChar "
		"pointToItem pointToLine pointToParagraph pointToWord preload preloadCast preloadEventAbort preloadMode "
		"preloadMovie prepend propertyDescriptionList queue rateShift rawNew resume reverse rewind rgbColor rollover "
		"sampleCount seconds selectedText setAlpha setPlayList setPref setScriptList showProps sound1 sound2 sound3 "
		"sound4 sound5 sound6 sound7 sound8 standard subtract subtractPin target transparent trimWhiteSpace unload "
		"unloadCast wait windowBehind windowInFront winPalette winPict winWave xFactoryList " },
	{ 850, 1000,
		"netTextresult " },
	{ 850, 9999,
		"actionsEnabled active3dRenderer adaptive addBackdrop addCamera addChild addModifier addOverlay addToWorld "
		"addVertex age all allocate alpha ambient ambientColor ambientForce angle angleBetween animationEnabled "
		"animationEnded animationStarted antiAliasThreshold attenuation attributeName attributeValue auto autoBlend "
		"autoMask axisAngle back backdrop backgroundColor bevelDepth bevelType bias bitmapSizes bitRate bitsPerSample "
		"blackAndWhite blendConstant blendConstantList blendFactor blendFunction blendFunctionList blendRange blendSource "
		"blendSourceList blendTime blockSize bone bones bonesPlayer bottomCap bottomRadius bottomSpacing boundary "
		"boundingSphere box breakConnection brightness broadcastProps bufferSize build burst buttonsEnabled bytesStreamed "
		"cacheDocverify camera cameraCount cameraPosition cameraRotation castMemberList characterSet charSpacing "
		"checkNetMessages child clearAtRender clearError clearValue clickMode clone cloneDeep cloneModelFromCastmember "
		"cloneMotionFromCastmember closed collideAny collideWith collision collisionData collisionNormal colorBuffer "
		"colorBufferDepth colorBufferRange colorList colorRange colors colorSteps compressed compressedMedia "
		"connectToNetServer constant copyrightInfo copyTo creaseAngle creases create createFolder creator cross "
		"crossProduct currentLoopState cursorSize curve cylinder debug debugPlaybackEnabled decayMode defaultRect "
		"defaultRectMode deleteCamera deleteFolder deleteGroup deleteLight deleteModel deleteModelResource deleteMotion "
		"deleteShader deleteTexture deleteVertex density depthBufferDepth depthBufferRange determinant diffuse "
		"diffuseColor diffuseLight diffuseLightMap direction directional directionalColor directionalPreset directX5_2 "
		"directX7_0 displayFace displayMode distance distanceTo distribution dot dotProduct drag emissive emitter "
		"enableFlashLingo enableHotspot endAngle endColor engraver eventPassMode exchange exists exponential exponential2 "
		"extension extrude3d face faceID far fieldOfView fillColor fillCycles fillDirection fillMode fillOffset fillScale "
		"findLabel firstIndent fixedLineSpace fixedRate flashRect flashToStage flat floodFill flush fog folder folderChar "
		"force frameCount free freeBlocks fromCastMember fromFile fromImageObject front gaussian generateNormals "
		"getBoneId getErrorString getHardwareInfo getHotSpotRect getNetAddressCookie getNetErrorString getNetMessage "
		"getNetOutgoingBytes getNextModifier getNormalized getNumberWaitingNetMessages getPeerConnectionList getPlaylist "
		"getRendererServices getTempPath getWorldTransform glossMap goToFrame gradient gradientType gravity group "
		"groupCount heightVertices high highlightPercentage highlightStrength hither hold hotSpot html hyperlink "
		"hyperlinkClicked hyperlinkRange hyperlinks hyperlinkState id3tags identity imageEnabled immovable immoveable "
		"importedFromFile inker insertBackdrop insertOverlay interpolate interpolateTo interval inverse invert invertMask "
		"isectNormal isectPosition isInWorld kerning kerningThreshold keyFrame keyframePlayer leftIndent lengthVertices "
		"level lifeTime light lightCount linear lineColor lineOffset loadFile loadPriority locked lockTranslation lod "
		"loopPositionReset low magnitude makeSublist maxSpeed maxTextureSize medium mesh meshCount meshDeform meshID "
		"minSpeed mode3d model modelA modelB modelCount modelResource modelResourceCount modelsUnderLoc modelsUnderRay "
		"modelUnderLoc modeNormal modifier modifiers motion motionCount mouseLevel mouseOverButton mousePick moveVertex "
		"moveVertexHandle mpegLayer multiply near nearFiltering neighbor netMIME newCamera newCurve newGroup newLight "
		"newMesh newModel newModelResource newMotion newParticle newShader newsprint newTask newTexture nextShader "
		"normalize normalList normals nudge numChannels numParticles numSegments okToQueryKeyboard openGL originalFont "
		"originH originMode originPoint originV orthographic orthoHeight osVersion overlay painter parseUrl particle "
		"pathStrength percentPlayed percentStreamed perpendicularTo perspective plane playBackMode playList playRate "
		"pointAt pointAtOrientation pointInHyperlink pointOfContact positionReset posterFrame preferred3dRenderer "
		"preloadBuffer preloadTime preMultiply preRotate preScale present preserveParent preserveWorld preTranslate "
		"primitives projection projectionAngle protect ptToHotSpotID qtRegisterAccessKey qtUnRegisterAccessKey quality "
		"radius randomVector read readValue realMedia recordFont ref reflection reflectionMap reflectivity region "
		"registerForEvent registerScript regPointVertex removeBackdrop removeFromWorld removeLast removeModifier "
		"removeOverlay rename renderer rendererDeviceList renderFormat renderStyle replace resetWorld resolution resolve "
		"resolveA resolveB resource revertToWorldDefaults rgba4444 rgba5550 rgba5551 rgba5650 rgba8880 rgba8888 "
		"rightIndent rootLock rootNode rotate rotationReset rtf savedLocal saveLocal scale scaleDown scaleMode scaleUp "
		"sds self sendEvent sendNetMessage setCollisionCallback setFlashProperty setNetBufferLimits setNetMessageHandler "
		"setNextModifier setVariable shader shaderCount shaderList shadowPercentage shadowStrength shininess shockwave3d "
		"silhouettes sizeRange smooth smoothness software soundChannel source specular specularColor specularLight "
		"specularLightMap sphere spot spotAngle spotDecay spriteSpaceToWorldSpace square stageToFlash start startAngle "
		"state static stats stream streamMode streamName streamSize streamStatus strokeColor strokeWidth style "
		"subdivision supportedTextureRenderFormats sw_directX5_2 sw_directX7_0 sw_openGL sweep swing tabCount tabs "
		"targetFrameRate tension texCoordList texCoords texture textureCoordinateGenerator textureCoordinateList "
		"textureCoordinates textureCount textureLayer textureList textureMember textureMode textureModeList "
		"textureRenderFormat textureRepeat textureRepeatList textureTransform textureTransformList textureType "
		"textureUnits tilt timeFrame timeMS timeStep toon topCap topRadius topSpacing transform translate triggerCallback "
		"tunnelDepth tunnelSteps tweenMode uniform unregisterAllEvents update useDiffuseWithTexture useHypertextStyles "
		"useLineOffset userData useTargetFrameRate uvCoord vector vectorp velocity vendor vertex vertexList vertices "
		"viewH viewPoint viewScale viewV volumeInfo waitForNetConnection warpMode widthVertices wind wire world "
		"worldPosition worldSpaceToSpriteSpace worldTransform wrapCylindrical wrapMode wrapPlanar wrapSpherical "
		"wrapTransform wrapTransformList write writeValue xAxis xy xz yAxis yon yz zAxis " },
	{ 900, 9999,
		"flashComponent setCallback " },
	{ 1000, 1100,
		"click directX8 " },
	{ 1000, 9999,
		"aboutInfo addMenu addMenuItem appearanceOptions channel clear closebox closeRequest collapseWindow commandKey "
		"dialog directXVersion dispatch displaySystemTrayMessage displayTemplate dockingenabled document dragRegionMask "
		"DVD environmentPropList fileFreeSize fileSize fileVersion flashObject fullscreen getLineHeight goLoop goNext "
		"goPrevious includevoid install javaScript jobject js jsgc jsunload licenseType lingo liveresize "
		"makeScriptedSprite maximize maximizebox maximized mediaXtraList mergeDisplayTemplate mergeProps metal "
		"minimizebox minimized netTextResult newMember notifyUser prepare removeMenu removeMenuItem removeScriptedSprite "
		"resizable restore revealWindow scripted scriptExecutionStyle scriptingXtraList scriptSyntax searchPathList "
		"sideTitlebar sizeState systemTrayIcon systemTrayTooltip timeoutHandler timeoutList titlebarOptions tool "
		"toolXtraList toSource toString traceScript transitionXtraList trayIconMouseDoubleClick trayIconMouseDown "
		"trayIconRightMouseDown trialTime uninstall windowsMedia windowtype " },
	{ 1100, 9999,
		"ConstraintDesc filter filterList matrixAddition matrixMultiply matrixMultiplyScalar matrixTranspose "
		"newColorRatio newMatrix " },
	{ 1150, 9999,
		"audioFilter bumpMapToNormalMap byteArray enableSecurityDialog getInstalledCharSets getSystemCharSet "
		"importByteArrayInto isCharSetInstalled loadPolicyFile " },
	{ 1200, 9999,
		"stereoscopyParallaxDiff " },
};

void Lingo::initSymbolNames() {
	// Director 2 and 3 write all in lower case
	const int version = MAX<int>(_vm->getVersion(), 400);
	_ownNames.clear();

	for (auto &it : symbolNames) {
		if (version < it.from || version >= it.to)
			continue;

		Common::StringTokenizer names(it.names);
		while (!names.empty()) {
			const Common::String name = names.nextToken();
			if (!name.empty())
				_ownNames[name] = name;
		}
	}
}

} // End of namespace Director
