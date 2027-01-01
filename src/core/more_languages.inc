// The rest of the languages: every one GitHub knows by its files (github-linguist's
// list) that languages.cpp has no table for. Their words are those pygments, or
// another editor's grammar, reads them by, where one does. A row: name, id, files (as in languages.cpp), how a line
// is commented, a block, its quotes, whose table it is read by when it has no words
// of its own, its words, its types, flags (1: case doesn't matter; 2: a comment only
// where it begins its line; 4: it has a mode and is told of in languages.cpp by its comments alone,
// so what is here goes first; 8: its capitals are
// text's, not types').
constexpr More kMore[] = {
    {"1C Enterprise", "1c-enterprise", "bsl os"sv, "//", "", "", "\"'", "", 
     "#delete #else #elsif #enddelete #endif #endinsert #endregion #if #insert #native #region #stack #use and break continue "
     "do else elsif enddo endfunction endif endprocedure endtry except export false function httpметод if in not null or "
     "procedure raise return then to true try undefined val var webцвета while windowsцвета windowsшрифты "
     "wsнаправлениепараметра"sv, 
     "accountingregisters accumulationregisters adrepresentation backgroundjobs businessprocesses calculationregisters catalogs "
     "chartsofaccounts chartsofcalculationtypes comsafearray comобъект configurationextensions constants cryptotoolsmanager "
     "dataprocessors deliverablenotifications documentjournals documents enums exchangeplans externaldataprocessors "
     "externaldatasources externalreports filestreams filtercriteria ftpсоединение fulltextsearch httpзапрос httpсервисответ "
     "httpсоединение inapppurchases infobaseusers informationregisters locationtools mailtools metadata multimediatools "
     "ostaskbar picturelib reports scheduledjobs sequences sessionparameters settingsstorages stylelib tasks telephonytools "
     "userworkhistory workingdateuse wsreferences wsопределения wsпрокси xbase xdtofactory xdtoserializer"sv, 1},
    {"4D", "4d", "4dm"sv, "//", "/*", "*/", "\"'", "", 
     "C_BOOLEAN C_COLLECTION C_LONGINT C_OBJECT C_PICTURE C_POINTER C_REAL C_TEXT C_VARIANT LL LLU LU NULL This UL ULL Ul Ull "
     "false for lU ll llU true"sv, "", 0},
    {"ABAP", "abap", "abap"sv, "\"", "", "", "'", "", 
     "abbreviated abstract add add-corresponding aliases align alpha as assert assign assigning authority-check back badi block "
     "break-point case cast catch changing check class class-data class-events class-methods class-pool clear collect color "
     "commit communication component components compute concatenate cond condense constants contexts continue controls conv "
     "country create currency customer-function data date decimals default deferred define definition delete-adjacent demand "
     "detail dialog directory divide divide-corresponding do dummy editor-call else elseif end-of-definition end-of-page "
     "end-of-selection endat endcase endcatch endclass enddo endform endfunction endif endinterface endloop endmethod endmodule "
     "endselect endtry endwhile enhancement enhancement-point enhancement-section events exact exception exceptions exit "
     "exit-command exponent export exporting extract fetch field field-groups field-symbol field-symbols fields for form format "
     "free from function function-pool having hide id if implementation import importing in include including index infotypes "
     "initialization interface interface-pool interfaces into inverted-date join key language leave length lines load "
     "load-of-program local log-point maximum message message-id method methods minimum modifier modify module move "
     "move-corresponding multiply multiply-corresponding new new-line new-page new-section next no-display no-extension nodes "
     "number object obligatory of off on others output-length overlay pack pad parameters percentage position print-control "
     "program provide public put raise raising range ranges read receive redefinition ref refresh reject replace report reserve "
     "resume retry return returning right rollback screen scroll search select select-options selection-screen shift sign "
     "single size skip sort split start-of-selection statics stop style submatches submit subscreen subtract "
     "subtract-corresponding sum summary summing supply switch syntax-check system-exceptions table tables time times timestamp "
     "timezone title to top-of-page transaction transfer transformation translate try type-pool type-pools types uline under "
     "unpack update using value values vary varying via wait when where while width window with write xsd zero"sv, "", 3},
    {"ABAP CDS", "abap-cds", "asddls"sv, "//", "/*", "*/", "\"'", "", 
     "abstract accesspolicy all allowed and annotate annotation as ascending aspect association bulk by bypass cache case child "
     "composition conditions custom default define depth descending directory distinct dynamic else end entity except extend "
     "false filter force from function grant group having hierarchy implemented incremental inherit inheriting inner intersect "
     "is join key leaves left load method multiple nodetype null of off on one or order outer parameters parent parents period "
     "preserving projection redefine returns right role root select siblings source start table then to true type union view "
     "when where with"sv, "$projection array"sv, 0},
    {"ABNF", "abnf", "abnf"sv, ";", "", "", "\"", "", "ALPHA BIT CHAR CR CRLF CTL DIGIT DQUOTE HEXDIG HTAB LF LWSP OCTET SP VCHAR WSP"sv, "", 8},
    {"ActionScript", "actionscript", "as"sv, "//", "/*", "*/", "\"'", "", 
     "Infinity NaN Void arguments break case catch class const continue default do dynamic each else extends false final for "
     "function get if implements import in instanceof interface internal intrinsic namespace native new null override package "
     "private protected public return set static super switch this throw true try typeof undefined var while with"sv, 
     "AVM1Movie Accessibility AccessibilityProperties ActionScriptVersion ActivityEvent AntiAliasType ApplicationDomain Array "
     "AsBroadcaster AsyncErrorEvent BevelFilter Bitmap BitmapData BitmapDataChannel BitmapFilter BitmapFilterQuality "
     "BitmapFilterType BlendMode BlurFilter Boolean ByteArray CSMSettings Camera Capabilities CapsStyle Class Color "
     "ColorMatrixFilter ColorTransform ContextMenu ContextMenuBuiltInItems ContextMenuEvent ContextMenuItem ConvultionFilter "
     "DataEvent Date DefinitionError DeleteObjectSample Dictionary DisplacmentMapFilter DisplacmentMapFilterMode DisplayObject "
     "DisplayObjectContainer DropShadowFilter EOFError Endian Error ErrorEvent EvalError Event EventDispatcher EventPhase "
     "ExternalInterface FileFilter FileReference FileReferenceList FocusDirection FocusEvent Font FontStyle FontType FrameLabel "
     "FullScreenEvent Function GlowFilter GradientBevelFilter GradientGlowFilter GradientType Graphics GridFitType "
     "HTTPStatusEvent IBitmapDrawable ID3Info IDataInput IDataOutput IDynamicPropertyOutput IDynamicPropertyWriter "
     "IEventDispatcher IExternalizable IME IMEConversionMode IMEEvent IOError IOErrorEvent IllegalOperationError "
     "InteractiveObject InterpolationMethod InvalidSWFError InvokeEvent JointStyle Key KeyLocation Keyboard KeyboardEvent "
     "LineScaleMode LoadVars Loader LoaderContext LoaderInfo LocalConnection Locale Math Matrix MemoryError Microphone "
     "MorphShape Mouse MouseEvent MovieClip MovieClipLoader Namespace NetConnection NetStatusEvent NetStream NewObjectSample "
     "Number Object ObjectEncoding PixelSnapping Point PrintJob PrintJobOptions PrintJobOrientation ProgressEvent Proxy QName "
     "RangeError Rectangle ReferenceError RegExp Responder SWFVersion Sample Scene ScriptTimeoutError Security SecurityDomain "
     "SecurityError SecurityErrorEvent SecurityPanel Selection Shape SharedObject SharedObjectFlushStatus SimpleButton Socket "
     "Sound SoundChannel SoundLoaderContext SoundMixer SoundTransform SpreadMethod Sprite StackFrame StackOverflowError Stage "
     "StageAlign StageDisplayState StageQuality StageScaleMode StaticText StatusEvent String StyleSheet SyncEvent SyntaxError "
     "System TextColorType TextField TextFieldAutoSize TextFieldType TextFormat TextFormatAlign TextLineMetrics TextRenderer "
     "TextSnapshot Timer TimerEvent Transform TypeError URIError URLLoader URLLoaderDataFormat URLRequest URLRequestHeader "
     "URLRequestMethod URLStream URLVariabeles VerifyError Video XML XMLDocument XMLList XMLNode XMLNodeType XMLSocket XMLUI "
     "int uint"sv, 0},
    {"AGS Script", "ags-script", "ash"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"AIDL", "aidl", "aidl"sv, "//", "/*", "*/", "\"'", "", 
     "const cpp_header enum false import in inout interface ndk_header oneway out package parcelable rust_type true union"sv, 
     "CharSequence FileDescriptor IBinder List Map ParcelFileDescriptor ParcelableHolder String boolean byte char double float "
     "int long void"sv, 0},
    {"Aiken", "aiken", "ak"sv, "//", "/*", "*/", "\"'", "", 
     "False True and as bench const else expect fail fn if is let once opaque or pub test todo trace type use validator via "
     "when"sv, "", 0},
    {"Aleo", "aleo", "aleo"sv, "//", "/*", "*/", "\"'", "", 
     "as closure const constant constructor false finalize function future import input into key mapping output owner private "
     "program public record self storage struct to transition true value view with"sv, "address boolean field group i128 i16 i32 i64 i8 identifier scalar signature string u128 u16 u32 u64 u8"sv, 0},
    {"ALGOL", "algol", "alg"sv, "", "(*", "*)", "\"", "", 
     "abs arctan begin comment cos do else end entier epsilon exp false fault for go goto iabs if inchar ininteger inreal label "
     "length ln maxint maxreal minreal outchar outinteger outreal outstring outterminator own procedure sign sin sqrt step stop "
     "switch then to true until value while"sv, "Boolean array integer real string"sv, 0},
    {"Alloy", "alloy", "als"sv, "--", "/*", "*/", "\"'", "", 
     "abstract after all always as before but check disj else eventually exactly expect extends for historically iden let lone "
     "no none once one release run seq set since some steps sum this triggered univ until var when"sv, "Int int"sv, 0},
    {"AMPL", "ampl", "ampl"sv, "#", "/*", "*/", "\"'", "", 
     "and by call cd check close coef coeff commands complements cover cross data default delete diff difference dimen "
     "dimension display div drop else end environ exists exit expand for forall format from function if in include inter "
     "intersect intersection interval less load mod model net_in net_out not obj objective option or pipe problem prod product "
     "purge quit redeclare reload remove repeat reset restore setof shell show solexpand solution solve sum symdiff then to "
     "to_come union unload update while within write xref"sv, 
     "Beta Cauchy Exponential Gamma IN INOUT Irand224 LOCAL Normal Normal01 OUT Poisson Uniform Uniform01 abs acos acosh alias "
     "arity asin asinh atan atan2 atanh binary card ceil char circular cos ctime exp first floor gsub ichar indexarity integer "
     "last length log log10 match max min next nextw num num0 ord ord0 ordered precision prev prevw print printf reversed round "
     "sin sinh sprintf sqrt sub substr symbolic tan tanh time trunc"sv, 0},
    {"AngelScript", "angelscript", "angelscript"sv, "//", "/*", "*/", "\"'", "", 
     "abstract and auto break case cast catch class const continue default dictionary do else enum explicit external false "
     "final for foreach from funcdef get if import in inout interface is mixin namespace not null or out override private "
     "property protected public ref return shared super switch this true try typedef while xor"sv, "array bool double float int int16 int32 int64 int8 set string uint uint16 uint32 uint64 uint8 void"sv, 0},
    {"Answer Set Programming", "answer-set-programming", "lp"sv, "%", "", "", "\"", "", 
     "#count #max #min #optimize #preference #sum action aso carries cp deliver grid highway maxmin minmax move node not occurs "
     "order pareto pickingStation pickup poset preference product putdown robot shelf subset superset value"sv, "object"sv, 0},
    {"APL", "apl", "apl dyalog"sv, "⍝", "", "", "\"'", "", 
     "Constructor Default Destructor Instance Keyed Method Numbered Overridable Override Private Public ReadOnly Shared Trigger "
     "WebMethod"sv, "", 0},
    {"Apollo Guidance Computer", "apollo-guidance-computer", "agc"sv, "#", "", "", "\"'", "", "", "", 0},
    {"AppleScript", "applescript", "applescript scpt"sv, "--", "", "", "\"'", "", 
     "as by considering continue else end error exit from get global if ignoring in it its local me my of prop property repeat "
     "return set tell then times to try until while whith"sv, 
     "about above activate after against animate append application applications around at attachment attachments back beep "
     "before behind below beneath beside between box boxs browser browsers bundle bundles but button buttons cell cells center "
     "character characters close color-panel color-panels control controls copy count data datas day days delay delete display "
     "document documents drawer drawers duplicate eighth event events every exists fifth first font font-panel font-panels "
     "fonts for formatter formatters fourth front given go hide highlight image images increment index item items last launch "
     "log make matrix matrixs menu menus middle month months movie movies new ninth offset on onto open open-panel open-panels "
     "over panel panels paragraph paragraphs pasteboard pasteboards pause play plugin plugins print put quit read register "
     "responder responders resume returning round run save-panel save-panels say scroll second select seventh show since sixth "
     "slider sliders some sound sounds start stepper steppers stop summarize synchronize tenth text texts that the third "
     "through thru toolbar toolbars update user-defaults user-defaultss view views where whose window windows word words write "
     "year years"sv, 0},
    {"ASN.1", "asn-1", "asn1"sv, "--", "/*", "*/", "\"'", "", 
     "ABSENT ABSTRACT-SYNTAX ALL APPLICATION AUTOMATIC BEGIN BY CHOICE CLASS COMPONENT COMPONENTS CONSTRAINED CONTAINING "
     "DEFAULT DEFINITIONS ENCODED END ENUMERATED EXPLICIT EXTENSIBILITY FALSE FROM IMPLICIT IMPLIED INCLUDES MAX MIN "
     "MINUS-INFINITY NULL OF OPTIONAL PATTERN PLUS-INFINITY PRESENT PRIVATE SEQUENCE SET SIZE TAGS TRUE UNIQUE UNIVERSAL WITH"sv, 
     "BMPString BOOLEAN EXTERNAL GeneralString GeneralizedTime GraphicString IA5String INTEGER ISO646String NumericString "
     "ObjectDescriptor PrintableString REAL RELATIVE-OID T61String TYPE-IDENTIFIER TeletexString UTCTime UTF8String "
     "UniversalString VideotexString VisibleString"sv, 0},
    {"Asymptote", "asymptote", "asy"sv, "//", "/*", "*/", "\"'", "", 
     "access and atleast break continue controls curl cycle do else explicit false for from if import include new newframe null "
     "operator private public quote restricted return static struct tension this true typedef unravel while"sv, 
     "Braid FitResult Label Legend TreeNode abscissa arc arrowhead binarytree binarytreeNode block bool bool3 bounds bqe circle "
     "conic coord coordsys cputime ellipse file filltype frame grid3 guide horner hsv hyperbola indexedTransform int inversion "
     "key light line linefit marginT marker mass object pair parabola path path3 pen picture point position projection real "
     "revolution scaleT scientific segment side slice splitface string surface tensionSpecifier ticklocate ticksgridT "
     "tickvalues transform transformation tree triangle trilinear triple vector vertex void"sv, 0},
    {"ATS", "ats", "dats hats sats"sv, "//", "/*", "*/", "\"", "", 
     "absprop abst0pe abstype absview absviewt0pe absviewtype absvt0pe absvtype and andalso as assume begin break case case- "
     "castfn class continue dataprop datasort datatype dataview dataviewtype datavtype dyn dynload else end exception extern "
     "fix fn for fun if implement implmnt in infix infixl infixr lam let llam local macdef macrodef method modprop modtype "
     "module nonfix of op or orelse overload par postfix praxi prefix prfn prfun primplement primplmnt propdef prval rec sif "
     "sortdef sta stadef staif staload stavar struct symelim symintr then try typedef union val val- var viewdef viewtypedef "
     "vtypedef when where while with withprop withtype withview withviewtype"sv, "object"sv, 0},
    {"Augeas", "augeas", "aug"sv, "#", "", "", "\"'", "", "", "", 8},
    {"AutoIt", "autoit", "au3"sv, ";", "", "", "\"", "", 
     "#endregion #forcedef #forceref #ignorefunc #include #include-once #notrayicon #onautoitstartregister #pragma #region "
     "#requireadmin and byref case const continuecase continueloop default dim do else elseif endfunc endif endregion endselect "
     "endswitch endwith enum exit exitloop false for forcedef forceref func global if ignorefunc in include include-once local "
     "next not notrayicon null onautoitstartregister or pragma redim region requireadmin return select static step switch then "
     "tidy_off tidy_on tidy_parameters to true until volatile wend while with"sv, 
     "@appdatacommondir @appdatadir @autoitexe @autoitpid @autoitversion @autoitx64 @com_eventobj @commonfilesdir @compiled "
     "@computername @comspec @cpuarch @cr @crlf @desktopcommondir @desktopdepth @desktopdir @desktopheight @desktoprefresh "
     "@desktopwidth @documentscommondir @error @exitcode @exitmethod @extended @favoritescommondir @favoritesdir "
     "@gui_ctrlhandle @gui_ctrlid @gui_dragfile @gui_dragid @gui_dropid @gui_winhandle @homedrive @homepath @homeshare "
     "@hotkeypressed @hour @ipaddress1 @ipaddress2 @ipaddress3 @ipaddress4 @kblayout @lf @localappdatadir @logondnsdomain "
     "@logondomain @logonserver @mday @min @mon @msec @muilang @mydocumentsdir @numparams @osarch @osbuild @oslang "
     "@osservicepack @ostype @osversion @programfilesdir @programscommondir @programsdir @scriptdir @scriptfullpath "
     "@scriptlinenumber @scriptname @sec @startmenucommondir @startmenudir @startupcommondir @startupdir @sw_disable @sw_enable "
     "@sw_hide @sw_lock @sw_maximize @sw_minimize @sw_restore @sw_show @sw_showdefault @sw_showmaximized @sw_showminimized "
     "@sw_showminnoactive @sw_showna @sw_shownoactivate @sw_shownormal @sw_unlock @systemdir @tab @tempdir @tray_id "
     "@trayiconflashing @trayiconvisible @username @userprofiledir @wday @windowsdir @workingdir @yday @year"sv, 1},
    {"AviSynth", "avisynth", "avsi"sv, "#", "", "", "\"'", "", 
     "__END__ break catch clip continue else false for func function global if last no return true try val while yes"sv, "array bool double float int long string"sv, 0},
    {"B (Formal Method)", "b-formal-method", "mch"sv, "//", "/*", "*/", "\"'", "", 
     "ABSTRACT_CONSTANTS ABSTRACT_VARIABLES ASSERT ASSERTIONS BE BEGIN CASE CHOICE CONCRETE_CONSTANTS CONCRETE_VARIABLES "
     "CONSTANTS CONSTRAINTS DEFINITIONS DO EITHER ELSE ELSIF END EXTENDS FALSE FIN FIN1 FIXME FOR HIDDEN_CONSTANTS "
     "HIDDEN_VARIABLES IF IMPLEMENTATION IMPORTS IN INCLUDES INITIALISATION INTER INVARIANT IS LET LOCAL_OPERATIONS MACHINE "
     "MODEL NAT1 NATURAL NATURAL1 OF OPERATIONS OR POW POW1 PRE PROMOTES PROPERTIES REFINEMENT REFINES SEES SELECT SETS SIGMA "
     "THEN THEOREMS THEORY TODO TRUE UNION USES VALUES VAR VARIABLES VARIANT VISIBLE_CONSTANTS VISIBLE_VARIABLES WHEN WHERE "
     "WHILE XLS XXX bfalse btrue not or"sv, "ANY BOOL INT INTEGER NAT STRING"sv, 0},
    {"BAML", "baml", "baml"sv, "//", "/*", "*/", "\"'", "", 
     "as await break catch catch_all class client const continue defer elif else endfilter endfor endif endmacro endraw enum "
     "extends false filter for function generator if implement implements in interface is let macro match null prompt raw "
     "requires retry_policy return self spawn template_string test testset throw throws true type upcast watch while with"sv, "Self audio bigint bool float image int json map never set string unknown"sv, 0},
    {"BASIC", "basic", "bas"sv, "'", "", "", "\"", "", 
     "ABS ACCESS ALIAS ANY APPEND AS ASC ATN BASE BEEP BINARY BLOAD BSAVE BYVAL CALL CALLS CASE CDBL CDECL CHAIN CHDIR CHR$ "
     "CINT CIRCLE CLEAR CLNG CLOSE CLS COLOR COM COMMAND$ COMMON CONST COS CSNG CSRLIN CVD CVDMBF CVI CVL CVS CVSMBF DATA DATE$ "
     "DECLARE DEF DEFDBL DEFINT DEFLNG DEFSNG DEFSTR DIM DO DOUBLE DRAW ELSE ELSEIF END ENDIF ENVIRON ENVIRON$ EOF ERASE ERDEV "
     "ERDEV$ ERL ERR ERROR EXIT EXP FIELD FILEATTR FILES FIX FOR FRE FREEFILE FUNCTION GET GOSUB GOTO HEX$ IF INKEY$ INP INPUT "
     "INPUT$ INSTR INT INTEGER IOCTL IOCTL$ IS KEY KILL LBOUND LCASE$ LEFT$ LEN LET LINE LIST LOC LOCAL LOCATE LOCK LOF LOG "
     "LONG LOOP LPOS LPRINT LSET LTRIM$ MID$ MKD$ MKDIR MKDMBF$ MKI$ MKL$ MKS$ MKSMBF$ MOD NAME NEXT OCT$ OFF ON OPEN OUT "
     "OUTPUT PAINT PALETTE PCOPY PEEK PEN PLAY PMAP POINT POKE POS PRESET PRINT PSET PUT RANDOM RANDOMIZE READ REDIM REM RESET "
     "RESTORE RESUME RETURN RIGHT$ RMDIR RND RSET RTRIM$ RUN SADD SCREEN SEEK SETMEM SGN SHARED SHELL SIGNAL SIN SINGLE SLEEP "
     "SOUND SPACE$ SPC SQR STATIC STEP STICK STOP STR$ STRIG STRING STRING$ SUB SWAP SYSTEM TAB TAN THEN TIME$ TIMER TO TROFF "
     "TRON TYPE UBOUND UCASE$ UEVENT UNLOCK UNTIL USING VAL VARPTR VARPTR$ VARSEG VIEW WAIT WEND WHILE WIDTH WINDOW WRITE"sv, "", 0},
    {"BBCode", "bbcode", "bbcode"sv, "", "<!--", "-->", "\"'", "", "", "", 8},
    {"Beef", "beef", "", "//", "/*", "*/", "\"'", "csharp", "", "", 0},
    {"Bend", "bend", "bend"sv, "#", "", "", "\"'", "", 
     "@unsafe Data Kind Quant Type as ask bend bind case def do else exs fold for fork if import in is lambda law let match "
     "open return switch type use when where with"sv, "object"sv, 0},
    {"Berry", "berry", "be"sv, "#", "", "", "\"'", "", 
     "as break continue def do elif else end except false for if import nil raise return self static super true try var while"sv, 
     "assert bool bytes call classname classof compile file input int isinstance issubclass list map module number open print "
     "range real size str type"sv, 0},
    {"Bison", "bison", "bison"sv, "//", "/*", "*/", "\"'", "", 
     "$accept $end $undefined %code %define %defines %lex-param %option %param %parse-param %printer %union error imports"sv, "YYLTYPE YYSTYPE"sv, 0},
    {"BitBake", "bitbake", "bb bbappend bbclass"sv, "#", "", "", "\"'", "", "EXPORT_FUNCTIONS addhandler addtask after before deltask include include_all inherit inherit_defer require"sv, "", 0},
    {"BlitzBasic", "blitzbasic", "decls"sv, ";", "", "", "\"", "", 
     "asc case chr const data default delete dim each else elseif end endif exit false field for forever function global gosub "
     "goto if include insert len local new next null pi read repeat restore return select step then to true type until wend "
     "while"sv, "", 1},
    {"BlitzMax", "blitzmax", "bmx"sv, "'", "", "", "\"", "", 
     "abs abstract asc assert case catch chr const continue default defdata delete eachin else elseif end endextern endfunction "
     "endif endmethod endselect endtry endtype endwhile exit extends extern false field final for forever framework function "
     "global goto if import incbin incbinlen incbinptr include len local max method min module moduleinfo new next null pi "
     "private public readdata release repeat restoredata return select self sgn sizeof step strict super superstrict then throw "
     "to true try type until var varptr wend while"sv, "ptr"sv, 1},
    {"Blueprint", "blueprint", "blp"sv, "//", "/*", "*/", "\"'", "", 
     "after bidirectional bind bind-property default destructive disabled false internal-child inverted no-sync-create null "
     "response suggested swapped sync-create template true"sv, "", 1},
    {"Bluespec", "bluespec", "bsv"sv, "//", "/*", "*/", "\"'", "", 
     "Action ActionValue BypassWire Clock DWire Either Empty FIFO FIFOF False Inout Maybe Module Power PulseWire RWire ReadOnly "
     "Reg RegFile Reset Rules Stmt True Vector Wire WriteOnly action actionvalue always ancestor assign automatic begin case "
     "casex casez cell clock clocked_by config deassign default default_clock default_reset defparam dependencies deriving "
     "design determines disable edge else end endaction endactionvalue endcase endconfig endfunction endgenerate endinstance "
     "endinterface endmethod endmodule endpackage endpar endprimitive endrule endrules endseq endspecify endtable endtask "
     "endtypeclass enum event export for force forever fork function generate genvar highz0 highz1 if ifnone import incdir "
     "include initial input_clock input_reset instance interface join large let liblist library localparam macromodule match "
     "matches medium method module negedge no_reset noshowcancelled numeric or output_clock output_reset package par parameter "
     "port posedge primitive provisos pull0 pull1 pulsestyle_ondetect pulsestyle_onevent realtime reg release repeat reset "
     "reset_by return rule rules same_family scalared schedule seq showcancelled signed small specify specparam strong0 strong1 "
     "struct supply0 supply1 table tagged task tri tri0 tri1 triand trior trireg type typeclass typedef union unsigned use "
     "vectored wait wand weak0 weak1 while wire wor"sv, 
     "Add Arith Array Bit BitExtend BitReduction Bits Bitwise Bool Bounded DefaultValue Div Eq FShow Int Integer IsModule List "
     "Literal Log Max Mul Nat Ord Real String TAdd TDiv TExp TLog TMax TMin TMul TSub UInt and buf bufif0 bufif1 cmos inout "
     "input integer nand nmos nor not notif0 notif1 output pmos pulldown pullup rcmos real rnmos rpmos rtranif0 rtranif1 time "
     "tran tranif0 tranif1 void xnor xor"sv, 0},
    {"Boo", "boo", "boo"sv, "//", "/*", "*/", "\"'", "", 
     "abstract and as break callable cast constructor continue def destructor do elif else ensure enum event except final for "
     "from get given goto if import in interface internal is isa not of or otherwise override partial pass private protected "
     "public raise ref return set static struct super transient try unless virtual when while yield"sv, 
     "__eval__ __switch__ array assert checked enumerate false filter getter len lock map matrix max min normalArrayIndexing "
     "null print property range rawArrayIndexing required self true typeof unchecked using yieldAll zip"sv, 0},
    {"Boogie", "boogie", "bpl"sv, "//", "/*", "*/", "\"'", "", 
     "action assert asserts assume async atomic axiom break call const else ensures exists false forall free function goto "
     "havoc if implementation invariant lambda left measure modifies old preserves procedure public requires return returns "
     "right then true type unique var while yield"sv, "bool int real ref"sv, 0},
    {"BQN", "bqn", "bqn"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Brainfuck", "brainfuck", "bf"sv, "", "", "", "\"'", "", "", "", 0},
    {"BrighterScript", "brighterscript", "bs"sv, "'", "", "", "\"", "", 
     "alias and as brsub catch class component const dim dynamic each else end enum extends false for function global goto if "
     "import in interface invalid library line_num longinteger mod namespace new next not or override param print private "
     "protected public rem return returns run step stop sub super then throw to top true try type while"sv, 
     "boolean double float integer object roappendfile roappinfo roappmanager roappmemorymonitor roappmemorymonitorevent "
     "roarray roassetcollection roassetfetcher roassetfetcherevent roassetpool roassetpoolfiles roassetrealizer "
     "roassetrealizerevent roassociativearray roaudioconfiguration roaudioevent roaudioeventmx roaudioguide roaudiometadata "
     "roaudiooutput roaudioplayer roaudioplayerevent roaudioplayermx roaudioresource robitmap roblockcipher roboolean "
     "robrightpackage robrsub robtclient robtclientevent robtclientmanager robtclientmanagerevent robtmanager robytearray "
     "rocanvaswidget rocaptionrenderer rocaptionrendererevent rocecinterface rocecrxframeevent rocecstatus rocecstatusevent "
     "rocectxcompleteevent rochannelmanager rochannelstore rochannelstoreevent rochardisplay roclockwidget "
     "rocoderegistrationscreen rocompositor roconfigurationelements rocontroldown rocontrolport rocontrolup rocreatefile "
     "rodatagramevent rodatagramreceiver rodatagramsender rodatagramsocket rodatetime rodevicecrypto rodevicecustomization "
     "rodeviceinfo rodeviceinfoevent rodiskerrorevent rodiskmonitor rodouble rodsa roelectron roelectronevent roevpcipher "
     "roevpdigest rofilesystem rofilesystemevent rofloat rofont rofontmetrics rofontregistry rofunction roglobal rogpiobutton "
     "rogpiocontrolport rogridscreen rogridscreenevent rohashgenerator rohdmihotplugevent rohdmiinputchanged "
     "rohdmioutputchanged rohdmistatus rohdmistatusevent rohmac rohtmlwidget rohtmlwidgetevent rohttpagent rohttpevent "
     "rohttpserver roimagebuffer roimagecanvas roimagecanvasevent roimagemetadata roimageplayer roimagewidget roinput "
     "roinputevent roint rointrinsicdouble roinvalid roirdownevent roirreceiver roirremote roirremotepress roirrepeatevent "
     "roirtransmitcompleteevent roirtransmitter roirupevent rojre rokeyboard rokeyboardpress rokeyboardscreen "
     "rokeyboardscreenevent rokeystore rolist rolistscreen rolistscreenevent rolocalization rolonginteger romediaserver "
     "romediastreamer romediastreamerevent romessagedialog romessagedialogevent romessageport romicrophone romicrophoneevent "
     "romimestream romimestreamevent ronetworkadvertisement ronetworkattached ronetworkconfiguration ronetworkdetached "
     "ronetworkdiscovery ronetworkhotplug ronetworkstatistics ronetworktimeevent ronodejs ronodejsevent roonelinedialog "
     "roonelinedialogevent roopenvpn roparagraphscreen roparagraphscreenevent ropasskey ropath ropinentrydialog "
     "ropinentrydialogevent roposterscreen roposterscreenevent ropowerevent ropowermanager roprogramguide roptp roptpevent "
     "roquadravoxbutton roquadravoxsns5 roreadfile roreadwritefile rorectangle roregex roregion roregistry roregistrysection "
     "roremoteinfo roresourcemanager rorsa rorssarticle rorssparser rortspstream rortspstreamevent roscreen rosearchhistory "
     "rosearchscreen rosearchscreenevent rosequencematcher rosequencematchevent roserialport rosgnode rosgnodeevent rosgscreen "
     "rosgscreenevent roslideshow roslideshowevent rosnmpagent rosnmpevent rosocketaddress rosocketevent rospringboardscreen "
     "rospringboardscreenevent rosprite rosqlitedatabase rosqliteevent rosqlitestatement rostorageattached rostoragedetached "
     "rostoragehotplug rostorageinfo rostreambyteevent rostreamconnectresultevent rostreamendevent rostreamlineevent "
     "rostreamqueue rostreamqueueevent rostreamsocket rostring rosyncmanager rosyncmanagerevent rosyncpool rosyncpoolevent "
     "rosyncpoolfiles rosyncpoolprogressevent rosyncspec rosystemlog rosystemlogevent rosystemtime rotcpconnectevent "
     "rotcpserver rotcpstream rotextfield rotextscreen rotextscreenevent rotexttospeech rotexttospeechevent rotexturemanager "
     "rotexturerequest rotexturerequestevent rotextwidget rotextwidgetevent rotimer rotimerevent rotimespan "
     "rotouchcalibrationevent rotouchevent rotouchscreen rotuner rotunerevent rouniversalcontrolevent roupnpactionresult "
     "roupnpcontroller roupnpdevice roupnpsearchevent roupnpservice roupnpserviceevent rourlevent rourltransfer rousbfilesystem "
     "rousbhidemulator rousbhidledemulatorevent rousbpowercontrol rovideoevent rovideoinput rovideomode rovideoplayer "
     "rovideoplayerevent rovideoscreen rovideoscreenevent rovirtualmemory rowritefile roxmlelement roxmllist string"sv, 1},
    {"Brightscript", "brightscript", "brs"sv, "'", "", "", "\"", "", 
     "alias and as brsub catch class component const dim dynamic each else end enum extends false for function global goto if "
     "import in interface invalid library line_num longinteger mod namespace new next not or override param print private "
     "protected public rem return returns run step stop sub super then throw to top true try type while"sv, 
     "boolean double float integer object roappendfile roappinfo roappmanager roappmemorymonitor roappmemorymonitorevent "
     "roarray roassetcollection roassetfetcher roassetfetcherevent roassetpool roassetpoolfiles roassetrealizer "
     "roassetrealizerevent roassociativearray roaudioconfiguration roaudioevent roaudioeventmx roaudioguide roaudiometadata "
     "roaudiooutput roaudioplayer roaudioplayerevent roaudioplayermx roaudioresource robitmap roblockcipher roboolean "
     "robrightpackage robrsub robtclient robtclientevent robtclientmanager robtclientmanagerevent robtmanager robytearray "
     "rocanvaswidget rocaptionrenderer rocaptionrendererevent rocecinterface rocecrxframeevent rocecstatus rocecstatusevent "
     "rocectxcompleteevent rochannelmanager rochannelstore rochannelstoreevent rochardisplay roclockwidget "
     "rocoderegistrationscreen rocompositor roconfigurationelements rocontroldown rocontrolport rocontrolup rocreatefile "
     "rodatagramevent rodatagramreceiver rodatagramsender rodatagramsocket rodatetime rodevicecrypto rodevicecustomization "
     "rodeviceinfo rodeviceinfoevent rodiskerrorevent rodiskmonitor rodouble rodsa roelectron roelectronevent roevpcipher "
     "roevpdigest rofilesystem rofilesystemevent rofloat rofont rofontmetrics rofontregistry rofunction roglobal rogpiobutton "
     "rogpiocontrolport rogridscreen rogridscreenevent rohashgenerator rohdmihotplugevent rohdmiinputchanged "
     "rohdmioutputchanged rohdmistatus rohdmistatusevent rohmac rohtmlwidget rohtmlwidgetevent rohttpagent rohttpevent "
     "rohttpserver roimagebuffer roimagecanvas roimagecanvasevent roimagemetadata roimageplayer roimagewidget roinput "
     "roinputevent roint rointrinsicdouble roinvalid roirdownevent roirreceiver roirremote roirremotepress roirrepeatevent "
     "roirtransmitcompleteevent roirtransmitter roirupevent rojre rokeyboard rokeyboardpress rokeyboardscreen "
     "rokeyboardscreenevent rokeystore rolist rolistscreen rolistscreenevent rolocalization rolonginteger romediaserver "
     "romediastreamer romediastreamerevent romessagedialog romessagedialogevent romessageport romicrophone romicrophoneevent "
     "romimestream romimestreamevent ronetworkadvertisement ronetworkattached ronetworkconfiguration ronetworkdetached "
     "ronetworkdiscovery ronetworkhotplug ronetworkstatistics ronetworktimeevent ronodejs ronodejsevent roonelinedialog "
     "roonelinedialogevent roopenvpn roparagraphscreen roparagraphscreenevent ropasskey ropath ropinentrydialog "
     "ropinentrydialogevent roposterscreen roposterscreenevent ropowerevent ropowermanager roprogramguide roptp roptpevent "
     "roquadravoxbutton roquadravoxsns5 roreadfile roreadwritefile rorectangle roregex roregion roregistry roregistrysection "
     "roremoteinfo roresourcemanager rorsa rorssarticle rorssparser rortspstream rortspstreamevent roscreen rosearchhistory "
     "rosearchscreen rosearchscreenevent rosequencematcher rosequencematchevent roserialport rosgnode rosgnodeevent rosgscreen "
     "rosgscreenevent roslideshow roslideshowevent rosnmpagent rosnmpevent rosocketaddress rosocketevent rospringboardscreen "
     "rospringboardscreenevent rosprite rosqlitedatabase rosqliteevent rosqlitestatement rostorageattached rostoragedetached "
     "rostoragehotplug rostorageinfo rostreambyteevent rostreamconnectresultevent rostreamendevent rostreamlineevent "
     "rostreamqueue rostreamqueueevent rostreamsocket rostring rosyncmanager rosyncmanagerevent rosyncpool rosyncpoolevent "
     "rosyncpoolfiles rosyncpoolprogressevent rosyncspec rosystemlog rosystemlogevent rosystemtime rotcpconnectevent "
     "rotcpserver rotcpstream rotextfield rotextscreen rotextscreenevent rotexttospeech rotexttospeechevent rotexturemanager "
     "rotexturerequest rotexturerequestevent rotextwidget rotextwidgetevent rotimer rotimerevent rotimespan "
     "rotouchcalibrationevent rotouchevent rotouchscreen rotuner rotunerevent rouniversalcontrolevent roupnpactionresult "
     "roupnpcontroller roupnpdevice roupnpsearchevent roupnpservice roupnpserviceevent rourlevent rourltransfer rousbfilesystem "
     "rousbhidemulator rousbhidledemulatorevent rousbpowercontrol rovideoevent rovideoinput rovideomode rovideoplayer "
     "rovideoplayerevent rovideoscreen rovideoscreenevent rovirtualmemory rowritefile roxmlelement roxmllist string"sv, 1},
    {"Bru", "bru", "bru"sv, "", "", "", "\"'", "", "assert body connect delete docs get head headers meta options post put query script tests trace vars"sv, "", 0},
    {"C3", "c3", "c3"sv, "//", "/*", "*/", "\"'", "", 
     "$alignof $assert $assignable $case $default $defined $echo $else $embed $endfor $endforeach $endif $endswitch $error "
     "$eval $exec $expand $extnameof $feat $feature $for $foreach $if $include $is_const $kindof $nameof $offsetof $qnameof "
     "$reflect $sizeof $stringify $switch $vaarg $vaconst $vacount $vaexpr $vasplat @align @allow_deprecated @asmname "
     "@benchmark @bigendian @builtin @callconv @cname @compact @const @constinit @dynamic @export @feat @finalizer @format @if "
     "@init @inline @jump @littleendian @local @maydiscard @mustinit @naked @noalias @nodiscard @noinit @noinline @nopadding "
     "@norecurse @noredzone @noreturn @nosanitize @nostackprobe @nostackprotector @nostrip @obfuscate @operator @operator_r "
     "@operator_s @optional @overlap @packed @public @pure @reflect @safeinfer @safemacro @section @simd @stackprobe "
     "@stackprotector @tag @test @unused @used @wasm @weak @weaklink @winmain alias asm assert attrdef attrmacro b64 bitstruct "
     "break case catch const constdef constset continue default defer do else enum excuse extern false faultdef fn for foreach "
     "foreach_r if import inline interface lengthof macro module nextcase null return static struct switch tlocal true try "
     "typedef union var while"sv, 
     "$Typefrom $Typeof $evaltype $typefrom $typeof $vatype any bfloat bool char double fault float float128 float16 ichar int "
     "int128 iptr isz long short sz typeid uint uint128 ulong untypedlist uptr ushort usz void"sv, 0},
    {"Caddyfile", "caddyfile", "caddyfile"sv, "#", "", "", "\"'", "", "", "", 8},
    {"Cadence", "cadence", "cdc"sv, "//", "/*", "*/", "\"'", "", 
     "access account all as as! as? attach auth break case continue contract create default destroy else emit execute false for "
     "from fun if import in include init let mapping nil post pre prepare priv pub remove return self switch to transaction "
     "true var view while"sv, "", 0},
    {"CameLIGO", "cameligo", "mligo"sv, "", "(*", "*)", "\"", "", "assert begin else end failwith fun if in let match rec then with"sv, "type"sv, 0},
    {"Cangjie", "cangjie", "cj"sv, "//", "/*", "*/", "\"'", "", 
     "IntNative This UIntNative VArray abstract adjoint adjointOf as break case catch class const continue differentiable do "
     "else enum except extend external false finally for foreign func grad if import in include init inout interface internal "
     "is let macro main match mut open operator override package primal private prop protected public quote redef return sealed "
     "spawn stage static struct super synchronized this throw true try type unsafe valWithGrad var vjp when where while"sv, 
     "Bool Float16 Float32 Float64 Int16 Int32 Int64 Int8 Nothing Option Rune String UInt16 UInt32 UInt64 UInt8 Unit"sv, 0},
    {"CAP CDS", "cap-cds", "cds"sv, "//", "/*", "*/", "\"'", "", 
     "Infinity NaN abstract action actions all and annotate annotation as asc aspect between by case cast class column columns "
     "const context cross current day default define definitions depends desc distinct element elements else enabled end entity "
     "enum escape event except excluding exists export extend extends false first from full function generated get group hana "
     "having hour identity import in index inner intersect into is join key language last layout leading left let like limit "
     "localized many masked merge minus minute minutes mixin mode month name namespace new no not null nulls off offset on one "
     "only or others outer parameters partition partitions priority projection prototype queue range ratio reset returns right "
     "row search second select service some start storage store super table technical then this to top trailing trim true type "
     "undefined union unique unload up using value values var view virtual when where with year yield"sv, 
     "Binary Boolean Date DateTime Decimal DecimalFloat Double Int16 Int32 Int64 Integer Integer64 LargeBinary LargeString "
     "Number String Time Timestamp UInt8 UUID any date set time timestamp"sv, 0},
    {"CartoCSS", "cartocss", "", "", "/*", "*/", "\"'", "", 
     "arial century comic courier futura garamond georgia helvetica impact lucida monospace sans-serif serif system tahoma "
     "times trebuchet utopia verdana webdings"sv, "Map symbol"sv, 0},
    {"Cedar", "cedar", "cedar"sv, "//", "", "", "\"'", "", "action context else false forbid has if in is like permit resource then true unless when"sv, "principal"sv, 0},
    {"Ceylon", "ceylon", "ceylon"sv, "//", "/*", "*/", "\"'", "", 
     "abstracts assert assign break case catch continue dynamic else exists extends false finally for given if in is let "
     "nonempty null of out outer return satisfies super switch then this throw true try while"sv, "function new value void"sv, 0},
    {"Charity", "charity", "", "%", "", "", "\"", "", "", "", 0},
    {"ChucK", "chuck", "ck"sv, "//", "/*", "*/", "\"'", "java", "", "", 0},
    {"CIL", "cil", "cil"sv, ";", "", "", "\"", "", 
     "all allow allowx and auditallow auditallowx block blockabstract blockinherit booleanif call category categoryalias "
     "categoryaliasactual categoryorder categoryset class classcommon classmap classmapping classorder classpermission "
     "classpermissionset common constrain context dccp defaultrange defaultrole defaulttype defaultuser deny devicetreecon dir "
     "dom domby dontaudit dontauditx eq expandtypeattribute false file filecon fsuse genfscon glblub h1 h2 handleunknown high "
     "ibendportcon ibpkeycon in incomp ioctl iomemcon ioportcon ipaddr l1 l2 level levelrange low low-high macro mls "
     "mlsconstrain mlsvalidatetrans name neq netifcon neverallow neverallowx nodecon not object_r or pcidevicecon perm "
     "permissionx pipe pirqcon policycap portcon r1 r2 r3 range rangetransition reject role roleallow roleattribute "
     "roleattributeset rolebounds roletransition roletype sctp self selinuxuser selinuxuserdefault sensitivity sensitivityalias "
     "sensitivityaliasactual sensitivitycategory sensitivityorder sid sidcontext sidorder socket source symlink t1 t2 target "
     "task tcp trans true tunable tunableif type typealias typealiasactual typeattribute typeattributeset typebounds typechange "
     "typemember typepermissive typetransition u1 u2 u3 udp unordered user userattribute userattributeset userbounds userlevel "
     "userprefix userrange userrole validatetrans xattr xor"sv, "any boolean char optional string"sv, 0},
    {"Cirru", "cirru", "cirru"sv, "", "", "", "\"'", "", "", "", 8},
    {"Clarion", "clarion", "clw"sv, "!", "", "", "\"'", "", 
     "accept and application assert astring beep begin bfloat4 bfloat8 break brush bstring button by case charset check choose "
     "class color combo compile create cursor custom cycle datatype dde detail do dock driverop ellipse else elsif end entry "
     "equate event execute exit false ff_ file float4 font footer form freeze function goto gradienttypes group header icon if "
     "image include index interface item itemize key level like line listzone loop match member memo menu menubar msgmode new "
     "not null ocx of ole omit once or orof panel paper parent pdecimal pen procedure program progress project prompt prop "
     "proplist pstring queue radio region reject report return routine section self separator sheet signed spin sreal std tab "
     "table then times to toolbar true ulong unsigned until ushort variant vbx view while window"sv, "any blob bool byte cstring date decimal double list long option real short size string text time"sv, 3},
    {"Clarity", "clarity", "clar"sv, ";", "", "", "\"", "", 
     "and append as-contract as-contract? as-max-len? asserts! at-block begin bit-and bit-not bit-or bit-shift-left "
     "bit-shift-right bit-xor block-height buff-to-int-be buff-to-int-le buff-to-uint-be buff-to-uint-le burn-block-height "
     "chain-id concat contract-call? contract-caller contract-hash? contract-of current-contract default-to define-constant "
     "define-data-var define-fungible-token define-map define-non-fungible-token define-private define-public define-read-only "
     "define-trait ed25519-verify element-at element-at? err false filter fold from-consensus-buff? ft-burn? ft-get-balance "
     "ft-get-supply ft-mint? ft-transfer? get get-bitcoin-tx-output? get-block-info? get-burn-block-info? "
     "get-stacks-block-info? get-tenure-info? hash160 if impl-trait index-of index-of? int-to-ascii int-to-utf8 is-eq is-err "
     "is-in-regtest is-none is-ok is-some is-standard keccak256 len let log2 map-delete map-get? map-insert map-set match merge "
     "mod nft-burn? nft-get-owner? nft-mint? nft-transfer? none not ok or pow principal-construct? principal-destruct? "
     "principal-of? print replace-at? response restrict-assets? secp256k1-decompress? secp256k1-recover? secp256k1-verify "
     "secp256r1-verify sha256 sha512 slice? some sqrti stacks-block-height stacks-block-time string-to-int? string-to-uint? "
     "stx-account stx-burn? stx-get-balance stx-liquid-supply stx-transfer-memo? stx-transfer? tenure-height to-ascii? "
     "to-consensus-buff? to-int to-uint true try! tx-sender tx-sponso tx-sponsor unwrap! unwrap-err! unwrap-err-panic "
     "unwrap-panic use-trait var-get var-set verify-merkle-proof with-all-assets-unsafe with-ft with-nft with-pox with-stacking "
     "with-staking with-stx xor"sv, "bool buff int list map optional principal string-ascii string-utf8 uint"sv, 0},
    {"Classic ASP", "classic-asp", "asp"sv, "'", "", "", "\"", "", 
     "and as byref byval call case class const dim do each else elseif empty end error execute exit explicit false for function "
     "get if in is let loop mod new next not nothing null on option or preserve private property public redim resume select set "
     "step sub then to true until wend while with xor"sv, "", 0},
    {"Clean", "clean", "icl dcl"sv, "//", "/*", "*/", "\"'", "", 
     "case ccall class code definition derive export foreign generic if implementation in infix infixl infixr instance let "
     "module of otherwise special stdcall system where with"sv, "", 0},
    {"Click", "click", "click"sv, "//", "/*", "*/", "\"'", "", "define elementclass false input library no output read require true write yes"sv, "", 0},
    {"CLIPS", "clips", "clp"sv, ";", "", "", "\"", "", "allowed-values and assert declare default export gensym modify not or printout retract salience slot type"sv, "", 0},
    {"CLLE", "clle", "clle"sv, "", "/*", "*/", "\"'", "", 
     "%addr %address %bin %binary %char %check %checkr %dec %int %len %lower %offset %ofs %parms %scan %size %sst %substring "
     "%switch %trim %triml %trimr %uint %uns %upper addacc addaje addalracne addalrd addalrslte addaspcpyd addautle addbkp "
     "addbnddire addcadmre addcadnode addccsclt addcfgle addcicscvt addcicsdct addcicsfct addcicsglt addcicsjct addcicspct "
     "addcicsppt addcicssit addcicstcs addcicstct addcicstst addckmksfe addclumon addclunode addcmdcrqa addcmne addcomsnmp "
     "addcrgdeve addcrgnode addcrqa adddevdmne adddire adddirinst adddirshd adddloaut adddnssig adddprreg adddprsub adddprsubm "
     "adddstclge adddstle adddstq adddstrte adddstsysn adddtadfn adddwdfn addemlcfge addenvvar addewcbcde addewcm addewcptce "
     "addewlm addexitpgm addfcte addfnttble addhacfgd addhdbdlfm addhysstgd addicfdeve addimgclge addipsifc addipsloc addipsrte "
     "addjobjs addjobqe addjobscde addjwdfn addkrbkte addkrbtkt addlanadpi addlfm addlible addliccrqa addlickey addlnk "
     "addmedbrm addmedibrm addmfs addmlmbrm addmsgd addmstpart addnck addnetjobe addnettble addnodle addnwsstgl addobjcrqa "
     "addoptctg addoptsvr addospfara addospfifc addospflnk addospfrng addpcltble addpexdfn addpexftr addpfcst addpfm addpftrg "
     "addpfvlm addpfxdlfm addpgm addpje addprbacne addprbslte addprdcrqa addprdlici addptfcrqa addrdbdire addrexbuf addripacp "
     "addripflt addripifc addripign addrjecmne addrjerdre addrjewtre addrmtdfn addrmtjrn addrptond addrpyle addrsccrqa addrtge "
     "addschidxe addsmtple addsoce addsrvtble addsvccpyd addsvraute addtapctg addtcphte addtcpifc addtcpport addtcpptp "
     "addtcprsi addtcprte addtcpsvr addtrc addtrcftr addusrsmtp addusrsnmp addwlcgrp addwlcprde addwse alcobj anslin ansqst "
     "anzcmdpfr anzdbf anzdbfkey anzdftpwd anzdprjrn anzlibbrm anzobjcvn anzpfrdta anzpgm anzprb anzprfact anzqry anzusrobj "
     "aping apyjrnchg apyjrnchgx apyptf apyrmtptf arexec arping askqst bchjob call callprc callsubr cd cfgaccweb cfgaccweb2 "
     "cfgdevasp cfgdevmlb cfgdstsrv cfggeomir cfgips cfgpfrcol cfgpm400 cfgpmagt cfgrpds cfgsyssec cfgtcp cfgtcpapp cfgtcpbp "
     "cfgtcpftp cfgtcphttp cfgtcplpd cfgtcpptp cfgtcprtd cfgtcprxc cfgtcpsmtp cfgtcpsnmp cfgtcpteln chdir chgacgcde chgactprfl "
     "chgactscde chgaje chgalracne chgalrd chgalrslte chgalrtbl chgamtdft chgaspa chgaspact chgaspcpyd chgaspssn chgatr chgaud "
     "chgaut chgautjs chgautle chgbckup chgbpa chgcad chgccsa chgcdefnt chgcfgl chgcfgle chgcicscvt chgcicsdct chgcicsfct "
     "chgcicsgrp chgcicsjct chgcicspct chgcicsppt chgcicssit chgcicssts chgcicstcs chgcicstct chgcicstst chgclnup chgcls chgclu "
     "chgclumon chgclunode chgclurcy chgcluver chgcmd chgcmdcrqa chgcmddft chgcmne chgcntinf chgcomsnmp chgcosd chgcrg "
     "chgcrgdeve chgcrgpri chgcrqa chgcrqd chgcsi chgctlappc chgctlasc chgctlbsc chgctlfnc chgctlhost chgctllws chgctlnet "
     "chgctlrtl chgctlrws chgctltap chgctlvws chgcurdir chgcurlib chgdbg chgddmf chgddmtcpa chgdevappc chgdevasc chgdevasp "
     "chgdevbsc chgdevcrp chgdevdsp chgdevfnc chgdevhost chgdevintr chgdevmlb chgdevnet chgdevnwsh chgdevopt chgdevprt "
     "chgdevrtl chgdevsnpt chgdevsnuf chgdevtap chgdhcpa chgdhcpsvr chgdire chgdirshd chgdirsvra chgdljs chgdloaud chgdloaut "
     "chgdloown chgdlopgp chgdnsa chgdocd chgdspf chgdsta chgdstd chgdstl chgdstpwd chgdstq chgdstrte chgdta chgdtaara chgdtajs "
     "chgemlcfge chgenvvar chgewcbcde chgewcm chgewcptce chgewlm chgexpscde chgfcnara chgfcnusg chgfct chgfcte chgfntrsc "
     "chgfnttble chgftpa chgftr chggphfmt chggphpkg chggrpa chghacfgd chghllptr chghttpa chghysstgd chghyssts chgicfdeve "
     "chgicff chgimgclg chgimgclge chgipla chgipsifc chgipsloc chgipstos chgjob chgjobd chgjobjs chgjobmlba chgjobq chgjobqe "
     "chgjobscde chgjobtyp chgjrn chgjrna chgjrnobj chgkbdmap chgkrbpwd chglanadpi chglf chglfm chglib chglibl chgliccrqa "
     "chglicinf chglinasc chglinbsc chglinddi chglineth chglinfax chglinfr chglinppp chglinsdlc chglintdlc chglintrn chglinwls "
     "chglinx25 chglnklbrm chglpda chgmedbrm chgmgdsysa chgmgrsrva chgmgtcol chgmnu chgmod chgmodd chgmsgd chgmsgf chgmsgq "
     "chgnck chgneta chgnetjobe chgnfsexp chgnfyjs chgnodgrpa chgntbd chgntpa chgnwifr chgnwsa chgnwscfg chgnwsd chgnwsstg "
     "chgnwsusra chgobjaud chgobjcrqa chgobjd chgobjown chgobjpgp chgopta chgoptvol chgospfa chgospfara chgospfifc chgospflnk "
     "chgospfrng chgoutq chgown chgpcoprf chgpdgprf chgpdmdft chgpexdfn chgpf chgpfcst chgpfm chgpftrg chgpgm chgpgmvar chgpgp "
     "chgpgrjs chgpj chgpje chgpldond chgpopa chgprb chgprbacne chgprbslte chgprdcrqa chgprdobjd chgprf chgprtf chgprxcmd "
     "chgpsfcfg chgptfcrqa chgptr chgpwd chgpwrscd chgpwrscde chgqrya chgqstdb chgrcyap chgrdbdire chgripa chgripflt chgripifc "
     "chgrjecmne chgrjerdre chgrjewtre chgrmtdfn chgrmtjrn chgrpyle chgrsccrqa chgrtda chgrtge chgrwspwd chgrxca chgs36 chgs36a "
     "chgs36msgl chgs36pgma chgs36prca chgs36srca chgsavf chgsbsd chgscdbrm chgschidx chgseca chgsecaud chgshrpool chgsmtpa "
     "chgsnmpa chgsplfa chgsrcpf chgsrva chgsrvagt chgsrvagta chgsrvcfg chgsrvpgm chgsrvpvda chgssnd chgssnmax chgsvccpyd "
     "chgsvcssn chgsvraute chgsysdira chgsysjob chgsyslibl chgsysval chgtapctg chgtapf chgtcpa chgtcpdmn chgtcphte chgtcpifc "
     "chgtcprte chgtcpsvr chgtelna chgtftpa chgtimzon chgusraud chgusrprf chgusrprti chgusrsmtp chgusrsnmp chgusrtrc chgvar "
     "chgvtmap chgwlcgrp chgwse chgwtr chkaspbal chkcmntrc chkdlo chkdnscfg chkdnszne chkexpbrm chkigctbl chkin chkmstkvv "
     "chkobj chkobjitg chkoptvol chkout chkpfrcol chkprdopt chkpwd chkrcdlck chktap clof close clrjobq clrlib clrmsgq clrmstkey "
     "clroutq clrpfm clrpool clrsavf clrsvrsec clrtrcdta cmd cmpjrnimg cmppfm cnlrjerdr cnlrjewtr commit copy copyright cprobj "
     "cpy cpyaudjrne cpycfgl cpydoc cpydstrpso cpyf cpyfcnara cpyfrmarcf cpyfrmdir cpyfrmimpf cpyfrmldif cpyfrmmsd cpyfrmpcd "
     "cpyfrmpcff cpyfrmqryf cpyfrmstmf cpyfrmtap cpygphfmt cpygphpkg cpyigcsrt cpyigctbl cpyjobjs cpylib cpymedibrm cpyopt "
     "cpypfrcol cpyptf cpyptfcvr cpyptfgrp cpyptfsavf cpysplf cpysrcf cpytcpht cpytoarcf cpytodir cpytoimpf cpytoldif cpytomsd "
     "cpytopcd cpytopcff cpytostmf cpytotap cpyvpncfgf crtafpdta crtalrtbl crtauthlr crtautl crtbndc crtbndcbl crtbndcl "
     "crtbndcpp crtbnddir crtbndrpg crtcad crtcblmod crtcblpgm crtcfgl crtcicsc crtcicscbl crtcicsgrp crtcicsmap crtckmksf "
     "crtcld crtclmod crtclpgm crtcls crtclu crtcmd crtcmod crtcosd crtcppmod crtcrg crtcrqd crtcsi crtctlappc crtctlasc "
     "crtctlbsc crtctlfnc crtctlhost crtctllws crtctlnet crtctlrtl crtctlrws crtctltap crtctlvws crtddmf crtddnscfg crtdevappc "
     "crtdevasc crtdevasp crtdevbsc crtdevcrp crtdevdsp crtdevfnc crtdevhost crtdevintr crtdevmlb crtdevnet crtdevnwsh "
     "crtdevopt crtdevprt crtdevrtl crtdevsnpt crtdevsnuf crtdevtap crtdfudspf crtdir crtdoc crtdprtbl crtdspf crtdstl "
     "crtdtaara crtdtadct crtdtaq crtdupobj crtedtd crtfcnara"sv, "", 1},
    {"Closure Templates", "closure-templates", "soy"sv, "//", "/*", "*/", "\"'", "", 
     "alias and as call case css default delcall delpackage deltemplate else elseif fallbackmsg for foreach if ifempty in let "
     "literal msg namespace not or param print switch template variant xid"sv, "any attributes bool float html int js list map null number string uri"sv, 0},
    {"Cloud Firestore Security Rules", "cloud-firestore-security-rules", "/firestore.rules"sv, "//", "/*", "*/", "\"'", "", "cloud create delete duration false function get if in is math null read request return true update user write"sv, "int list string"sv, 0},
    {"Clue", "clue", "clue"sv, "//", "/*", "*/", "\"'", "", 
     "@define @else @else_if @else_ifcmp @else_ifdef @else_iflua @else_ifndef @else_ifos @error @if @ifcmp @ifdef @iflua "
     "@ifndef @ifos @import @macro @print _G _VERSION break catch continue default else elseif enum false fn for global goto if "
     "in local loop macro match meta method nil of return self static true try until while with"sv, "", 0},
    {"COBOL", "cobol", "cob cbl ccp cobol cpy"sv, "*", "", "", "\"'", "", 
     "accept access add address advancing after all allocate alphabet alphabetic alphabetic-lower alphabetic-upper alphanumeric "
     "alphanumeric-edited also alter alternate any are area areas argument-number argument-value as ascending assign at auto "
     "auto-skip automatic autoterminate background-color based beep before bell blank blink block bottom by byte-length call "
     "cancel chaining character characters class close code code-set col collating cols column columns comma command-line "
     "commit common compute configuration constant contains content continue control controls converting copy corr "
     "corresponding count crt currency cursor cycle data date day day-of-week de debugging decimal-point declaratives default "
     "delete delimited delimiter depending descending detail disk display divide division down duplicates dynamic ebcdic else "
     "end end-accept end-add end-call end-compute end-delete end-display end-divide end-evaluate end-if end-multiply "
     "end-of-page end-perform end-read end-return end-rewrite end-search end-start end-string end-subtract end-unstring "
     "end-write entry environment environment-name environment-value eol eop eos erase error escape evaluate exception "
     "exclusive exit extend external fd file file-control file-id filler final first fixed float-long float-short footing for "
     "foreground-color forever format free from full function function-id generate giving global go goback group heading "
     "highlight i-o i-o-control id identification if ignore ignoring in index indexed indicate initial initialize initialized "
     "initiate input input-output inspect into intrinsic invalid invoke is just justified key label last leading left length "
     "limit limits linage linage-counter line lines linkage local-storage locale lock lowlight manual memory merge minus mode "
     "move multiple multiply national national-edited native negative next no null nulls number numbers numeric numeric-edited "
     "object-computer occurs of off omitted on only open optional order organization other output overflow overline "
     "packed-decimal padding page paragraph perform plus pointer position positive present previous printer printing procedure "
     "procedure-pointer procedures proceed program program-id program-pointer prompt quote quotes raise random rd read record "
     "recording records recursive redefines reel reference relative release remainder removal renames replacing report "
     "reporting reports repository required reserve resume return returning reverse-video rewind rewrite right rollback rounded "
     "run same screen scroll sd search section secure segment-limit select sentence separate sequence sequential set sharing "
     "sign signed signed-int signed-long signed-short size sort sort-merge source source-computer special-names standard "
     "standard-1 standard-2 start status stop string subkey subtract sum suppress symbolic sync synchronized tallying tape "
     "terminate test then through thru time times to top trailing transform type underline unit unlock unsigned unsigned-int "
     "unsigned-long unsigned-short unstring until up update upon usage use using validate value values varying wait when with "
     "words working-storage write yyyyddd yyyymmdd"sv, "binary binary-c-long binary-char binary-double binary-long binary-short false true"sv, 3},
    {"CodeQL", "codeql", "ql qll"sv, "//", "/*", "*/", "\"'", "", 
     "abstract and as cached class else exists extends external final forall from if implements import in instanceof library "
     "module not or override predicate private query select then where"sv, "boolean date float h i int s string t"sv, 0},
    {"ColdFusion CFC", "coldfusion-cfc", "cfc"sv, "//", "/*", "*/", "\"'", "", 
     "AND CONTAINS DOES EQ EQUAL EQV GE GREATER GT GTE IMP IS LE LESS LT LTE NEQ NOT OR THAN XOR abort application "
     "argumentcollection arguments attributes binary break caller case catch cgi client component continue default do else exit "
     "false finally flash for form function guid if in key local may new no null numeric package private public query remote "
     "request required rethrow return self server session struct switch this thistag thread throw true try url var variables "
     "while xml yes"sv, "any array boolean date string uuid void"sv, 0},
    {"Compact", "compact", "compact"sv, "//", "/*", "*/", "\"'", "", 
     "as assert await break case catch circuit class const constructor continue contract debugger default delete disclose do "
     "else emit enum export extends false finally fold for from function if implements import in include instanceof interface "
     "ledger let module new null of package pad pragma prefix private protected public pure return sealed slice static struct "
     "super switch this throw true try type typeof var while with witness yield"sv, "Boolean Bytes Field Opaque Uint Vector map void"sv, 0},
    {"Component Pascal", "component-pascal", "cps"sv, "", "(*", "*)", "\"", "", 
     "ABS ABSTRACT ARRAY ASH ASSERT BEGIN BITS BY CAP CASE CHR CLOSE CONST DEC DIV DO ELSE ELSIF EMPTY END ENTIER EXCL EXIT "
     "EXTENSIBLE FALSE FOR HALT IF IMPORT IN INC INCL INF IS LEN LIMITED LONG LOOP MAX MIN MOD MODULE NEW NIL ODD OF OR ORD OUT "
     "POINTER PROCEDURE RECORD REPEAT RETURN SHORT SHORTCHAR SHORTINT SIZE THEN TO TRUE TYPE UNTIL VAR WHILE WITH"sv, "ANYPTR ANYREC BOOLEAN BYTE CHAR INTEGER LONGINT REAL SET SHORTREAL"sv, 0},
    {"CoNLL-U", "conll-u", "conllu conll"sv, "#", "", "", "\"'", "", "", "", 8},
    {"Cool", "cool", "", "--", "", "", "\"'", "", "case class else esac false fi if in inherits isvoid let loop new not of pool self then true while"sv, "Bool IO Int Object SELF_TYPE String"sv, 0},
    {"CQL", "cql", "cql"sv, "//", "/*", "*/", "\"'", "", 
     "ACCESS ADD AGGREGATE ALL ALLOW ALTER AND ANN APPLY AS ASCII AUTHORIZE BATCH BEGIN BY CALLED CLUSTERING COLUMNS COMMIT "
     "CONFIG CONSISTENCY COUNTER CREATE CUSTOM DELETE DESCRIBE DISTINCT DROP DURABLE_WRITES EACH_QUORUM EDGE EXECUTE EXISTS "
     "FILTERING FINALFUNC FROM FROZEN FUNCTION FUNCTIONS GRANT GROUP HAVING ID IF IN INDEX INET INITCOND INSERT INTO IS KEY "
     "KEYSPACE KEYSPACES LABEL LANGUAGE LEVEL LIKE LIMIT LOCAL_ONE LOCAL_QUORUM LOGIN MATERIALIZED MBEAN MBEANS MODIFY "
     "NOSUPERUSER NOT NULL OFFSET ON ONE OPTIONS OR ORDER PARTITION PASSWORD PATTERN PERMISSIONS PRIMARY PROFILES PROXY QUORUM "
     "RENAME REPLACE REPLICATION RETURNS REVOKE ROLE ROLES ROWS SEARCH SELECT SFUNC SMALLINT STATIC STYPE SUPERUSER TABLE THREE "
     "TIMEUUID TINYINT TO TRUNCATE TWO TYPE UPDATE USE USER USERS USING VALUES VARCHAR VARINT VERTEX VIEW WHERE WITH false "
     "graph_engine null true"sv, "BIGINT BLOB BOOLEAN DATE DECIMAL DOUBLE FLOAT INT JSON LIST MAP SET TEXT TIME TIMESTAMP TUPLE UUID"sv, 0},
    {"CSON", "cson", "cson"sv, "#", "", "", "\"'", "", 
     "Infinity NaN __bind __extends __hasProp __indexOf __slice and arguments as async await break by case catch class const "
     "continue debugger default delete do else enum export extends false finally for from function if implements import in "
     "instanceof interface let loop native new no not null of off on or package private protected public return static super "
     "switch then this throw true try typeof undefined unless until var when while with yes yield"sv, 
     "Array ArrayBuffer Blob Boolean Date Function Int16Array Int32Array Int64Array Int8Array Map Math Number Object Proxy "
     "RegExp Set String Uint16Array Uint32Array Uint64Array Uint8Array WeakMap XMLHttpRequest console document void window"sv, 0},
    {"Csound", "csound", "orc udo"sv, ";", "", "", "\"", "", 
     "do else elseif endif endin endop enduntil fi goto if igoto instr ithen kgoto kthen od opcode return rireturn then until "
     "while"sv, "lua_exec lua_opdef printks prints pylrun pylruni pylrunt pyrun pyruni pyrunt readscore scoreline scoreline_i"sv, 0},
    {"Csound Score", "csound-score", "sco"sv, ";", "", "", "\"", "", "B C a b d e f i m n q s t v x y z"sv, "", 0},
    {"Curry", "curry", "curry"sv, "--", "{-", "-}", "\"", "", 
     "as case class data default deriving do else export external fcase foreign free hiding if import in infix infixl infixr "
     "instance let mdo module newtype of qualified then type where"sv, "Bool Char Double Either FilePath Float IO IOError Int Integer Maybe Ordering ReadS ShowS String"sv, 0},
    {"D2", "d2", "d2"sv, "#", "", "", "\"'", "", 
     "animated bold border-radius class classes constraint direction double-border dst false fill fill-pattern filled font "
     "font-color font-size grid-columns grid-gap grid-rows height horizontal-gap icon italic label layers left link multiple "
     "near null on_click opacity scenarios shadow shape source-arrowhead src steps stroke stroke-dash stroke-width style "
     "target-arrowhead text-transform tooltip top true underline vars vertical-gap width"sv, "", 8},
    {"Dafny", "dafny", "dfy"sv, "//", "/*", "*/", "\"'", "", 
     "abstract allocated as assert assume break by calc case catch class codatatype colemma const constructor copredicate "
     "datatype decreases else ensures exists expect export extends false finally forall fresh function ghost if import in "
     "include inductive invariant iterator label lemma match method modifies modify module new newtype null old opened "
     "predicate print protected provides reads refines requires return returns reveal reveals static then this throw trait true "
     "try twostate type unchanged var where while witness yield yields"sv, "ORDINAL array bool bv0 char imap int iset map multiset nat object real seq set string"sv, 0},
    {"Daslang", "daslang", "das"sv, "//", "/*", "*/", "\"'", "", 
     "abstract addr aka as assume auto bitfield break capture cast class const continue def default defer defer_delete delete "
     "deref elif else enum expect explicit false finally for goto if implicit in include inscope is label let match match_expr "
     "match_type module multi_match new null operator options override panic pass private public recover reinterpret require "
     "return sealed shared static static_elif static_if static_match struct template true try type typedecl typedef typeinfo "
     "uninitialized unsafe upcast var variant where while with yield"sv, 
     "array block bool double fixed_array float float2 float3 float4 function generator int int16 int2 int3 int4 int64 int8 "
     "iterator lambda range range64 smart_ptr string table tuple uint uint16 uint2 uint3 uint4 uint64 uint8 urange urange64 "
     "void"sv, 0},
    {"DataFlex", "dataflex", "", "//", "/*", "*/", "\"'", "", 
     "#CHKSUB #COMMAND #ELSE #ENDCOMMAND #ENDHEADER #ENDIF #HEADER #IF #IFDEF #IFNDEF #IFSUB #Include #Replace #Warning Abort "
     "Abort_Transaction Activate_View Add Add_Index Add_Relation All AmbiguousFunctions Append Append_Output Attach Begin "
     "Begin_Row Begin_Transaction Between Break Broadcast Broadcast_Focus ByRef CallStackDump Call_Driver Case Cd_End_Object "
     "Cd_Popup_Object Class Clear Close Close_Input Close_Output CompilerLevelWarning CompilerWarnings Composite Constrain "
     "Constrained_Clear Constrained_Find Constraint_Set Constraint_Validate CopyFile Copy_Records Copy_db Create_Field "
     "Create_Index Currency DFBeginHeader DFBottomMargin DFCreate_Menu DFEndHeader DFFont DFFontSize DFHeaderFrame "
     "DFHeaderLineCheck DFHeaderMargin DFHeaderPos DFHeaderWrap DFLeftMargin DFLineCheck DFRightMargin DFTopMargin DFWrite "
     "DFWriteBMP DFWriteEllip DFWriteLine DFWriteLn DFWriteLnPos DFWritePos DFWriteRect DFWriteXYLine DWord Declare_Datafile "
     "Decrement Deferred_View Define Delegate Delete Delete_Field Delete_Index Delete_db Direct_Input Direct_Output Diskfree Do "
     "Else End End_Class End_Composite End_Entity End_Enum_List End_Enumeration_List End_For_All End_Function End_Menu "
     "End_Object End_Procedure End_Pull_Down End_Row End_Struct End_Transaction Entity Entry_Item Enum_List Enumeration_List "
     "EraseFile Error External_Function False Field Field_Map File_Exist File_Field Fill_Field Find Flush_Output For For_All "
     "Forward Found Function Function_Return General Get GetDskInfo Get_Argument_Size Get_Attribute Get_Channel_Position "
     "Get_Channel_Size Get_Current_Directory Get_Current_Input_Channel Get_Current_Output_Channel Get_Current_User_Count "
     "Get_Date_Attribute Get_Directory Get_Environment Get_FieldNumber Get_Field_Value Get_FileNumber Get_File_Mod_Time "
     "Get_File_Path Get_Icon_Count Get_Licensed_Max_Users Get_StrictEval Get_Transaction_Retry Get_Windows_Directory Global "
     "Global_Variable Goto Handle If IfExp IfLine Import_Class_Protocol Include Include_Resource Include_Text Increment Index "
     "Item Load_Def Load_Driver Lock Login Logout LongPtr Loop Make_Directory Make_File Make_Temp_File Move NewRecord On_Item "
     "On_Key Open Output Output_Aux_File Output_Wrap Overloaded Playwave Pointer Print Print_Wrap Procedure Procedure_Return "
     "Procedure_Section Property Read Read_Block Read_Hex Readln Recursive Register_Function Register_Object Register_Procedure "
     "Registration Relate Remove_Directory RenameFile Repeat Report_Breaks Reread Returns RowID Runprogram Save SaveRecord Self "
     "Send SeqEof SeqEol Set_Argument_Size Set_Attribute Set_Channel_Position Set_Date_Attribute Set_Directory Set_Field_Value "
     "Set_File_Mod_Time Set_Relate Set_StrictEval Set_Transaction_Retry Show Showln Sleep Sort Start_UI Struct Structure_Abort "
     "Structure_Copy Structure_End Structure_Start Subtract Sysdate Timespan True UBigInt UChar UInteger ULongPtr UShort "
     "Unicode Unload_Driver Unlock Until Use Valid_Drive Variant Vconstrain Version_Information Vfind WString Wait WebGet "
     "WebPublishFunction WebPublishProcedure WebRegisterPath WebSet WebSetResponsive While Write Write_Hex Writeln ZeroFile "
     "ZeroString by channel for from of to"sv, 
     "Address BigInt Boolean Char Date DateTime Decimal Float Integer Nothing Number Object Real Set Short String Time"sv, 0},
    {"DataWeave", "dataweave", "dwl"sv, "//", "/*", "*/", "\"'", "", 
     "%dw and annotation as case default do else false from fun if import input internal is match not ns null or output private "
     "true type unless update using var"sv, "", 0},
    {"DAX", "dax", "dax"sv, "//", "/*", "*/", "\"'", "", 
     "ABS ACCRINT ACCRINTM ACOS ACOSH ACOT ACOTH ADDCOLUMNS ADDMISSINGITEMS ALL ALLCROSSFILTERED ALLEXCEPT ALLNOBLANKROW "
     "ALLSELECTED AMORDEGRC AMORLINC AND APPROXIMATEDISTINCTCOUNT ASIN ASINH ATAN ATANH AVERAGE AVERAGEA AVERAGEX BLANK "
     "CALCULATE CALCULATETABLE CALENDAR CALENDARAUTO CEILING CLOSINGBALANCEMONTH CLOSINGBALANCEQUARTER CLOSINGBALANCEYEAR "
     "COALESCE COLUMNSTATISTICS COMBIN COMBINA COMBINEVALUES CONCATENATE CONCATENATEX CONTAINS CONTAINSROW CONTAINSSTRING "
     "CONTAINSSTRINGEXACT CONVERT COS COSH COT COTH COUNT COUNTA COUNTAX COUNTBLANK COUNTROWS COUNTX COUPDAYBS COUPDAYS "
     "COUPDAYSNC COUPNCD COUPNUM COUPPCD CROSSFILTER CROSSJOIN CUMIPMT CUMPRINC CURRENCY CURRENTGROUP CUSTOMDATA DATATABLE "
     "DATEADD DATEDIFF DATESBETWEEN DATESINPERIOD DATESMTD DATESQTD DATESYTD DATEVALUE DAY DB DDB DEFINE DEGREES DETAILROWS "
     "DISC DISTINCT DISTINCTCOUNT DISTINCTCOUNTNOBLANK DIVIDE DOLLARDE DOLLARFR DURATION EARLIER EARLIEST EDATE EFFECT "
     "ENDOFMONTH ENDOFQUARTER ENDOFYEAR EOMONTH ERROR EVALUATE EVEN EXACT EXCEPT EXP FACT FALSE FILTER FILTERS FIND FIRSTDATE "
     "FIRSTNONBLANK FIRSTNONBLANKVALUE FIXED FLOOR FORMAT FV GCD GENERATE GENERATEALL GENERATESERIES GEOMEAN GEOMEANX GROUPBY "
     "HASH HASONEFILTER HASONEVALUE HOUR IF IFERROR IGNORE IN INTERSECT INTRATE IPMT ISAFTER ISBLANK ISCROSSFILTERED ISEMPTY "
     "ISERROR ISEVEN ISFILTERED ISINSCOPE ISLOGICAL ISNONTEXT ISNUMBER ISODD ISONORAFTER ISPMT ISSELECTEDMEASURE ISSUBTOTAL "
     "ISTEXT KEEPFILTERS KEYWORDMATCH LASTDATE LASTNONBLANK LASTNONBLANKVALUE LCM LEFT LEN LN LOG LOG10 LOOKUPVALUE LOWER MAX "
     "MAXA MAXX MDURATION MEDIAN MEDIANX MID MIN MINA MINUTE MINX MOD MONTH MROUND NATURALINNERJOIN NATURALLEFTOUTERJOIN "
     "NEXTDAY NEXTMONTH NEXTQUARTER NEXTYEAR NOMINAL NONVISUAL NOT NOW NPER ODD ODDFPRICE ODDFYIELD ODDLPRICE ODDLYIELD "
     "OPENINGBALANCEMONTH OPENINGBALANCEQUARTER OPENINGBALANCEYEAR OR PARALLELPERIOD PATH PATHCONTAINS PATHITEM PATHITEMREVERSE "
     "PATHLENGTH PDURATION PERMUT PI PMT POWER PPMT PREVIOUSDAY PREVIOUSMONTH PREVIOUSQUARTER PREVIOUSYEAR PRICE PRICEDISC "
     "PRICEMAT PRODUCT PRODUCTX PV QUARTER QUOTIENT RADIANS RAND RANDBETWEEN RANKX RATE RECEIVED RELATED RELATEDTABLE "
     "REMOVEFILTERS REPLACE REPT RETURN RIGHT ROLLUP ROLLUPADDISSUBTOTAL ROLLUPGROUP ROLLUPISSUBTOTAL ROUND ROUNDDOWN ROUNDUP "
     "ROW RRI SAMEPERIODLASTYEAR SAMPLE SEARCH SECOND SELECTCOLUMNS SELECTEDMEASURE SELECTEDMEASURENAME SELECTEDVALUE SIGN SIN "
     "SINH SLN SQRT SQRTPI STARTOFMONTH STARTOFQUARTER STARTOFYEAR SUBSTITUTE SUBSTITUTEWITHINDEX SUM SUMMARIZE "
     "SUMMARIZECOLUMNS SUMX SWITCH SYD TAN TANH TBILLEQ TBILLPRICE TBILLYIELD TIMEVALUE TODAY TOPN TOPNPERLEVEL TOPNSKIP "
     "TOTALMTD TOTALQTD TOTALYTD TREATAS TRIM TRUE TRUNC UNICHAR UNICODE UNION UPPER USERCULTURE USERELATIONSHIP USERNAME "
     "USEROBJECTID USERPRINCIPALNAME UTCNOW UTCTODAY VALUE VALUES VAR VDB WEEKDAY WEEKNUM XIRR XNPV YEAR YEARFRAC YIELD "
     "YIELDDISC YIELDMAT"sv, "DATE INT TIME"sv, 0},
    {"DM", "dm", "dm"sv, "//", "/*", "*/", "\"'", "", 
     "DEBUG DM_BUILD DM_VERSION FALSE FILE_DIR TRUE __FILE__ __LINE__ __MAIN__ args as break catch const continue del do else "
     "endif final for global goto if ifdef ifndef in new null operator proc return sleep spawn src static step switch throw tmp "
     "to try usr var vars verb while world"sv, 
     "alist area atom client database datum exception generator icon image list matrix mob mutable_appearance obj particles "
     "pixloc regex savefile set sound turf vector"sv, 0},
    {"Dogescript", "dogescript", "djs"sv, "", "", "", "\"'", "", "", "", 8},
    {"DTrace", "dtrace", "", "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"Dune", "dune", "/dune /dune-project /dune-workspace"sv, ";", "", "", "\"", "", 
     "CC CXX action alias alias_rec aliases allow_unused_libraries always api_version applies_to arch_sixtyfour architecture "
     "archive_name archives backend bin bin-available bin_annot binaries build_flags_resolver build_info build_runtime_flags "
     "c_flags c_library_flags c_names cinaps cma cmi cmo cmx cmxa compilation_mode compile_flags concurrency configurator "
     "context_name copy_files coq cram ctypes cxx cxx_flags cxx_names data_module data_only_dirs default_implementation dep "
     "deprecated_library_name deps dirs documentation dune_site dynamic_include emit emit_stdlib enabled_for enabled_if env "
     "env-vars env_var errno_policy exe executable executables exit_module explain ext_asm ext_dll ext_exe ext_lib ext_obj "
     "ext_plugin external_library_name extra_deps extra_objects extracted_modules fallback false file files flags "
     "foreign_archives foreign_library foreign_stubs formatting from function_description functor future_syntax "
     "generate_project_file generate_sites_module generated_entry_point generated_types glob_files headers ignored_subdirs "
     "ignoring_promoted_rule implements include include_dir include_dirs include_subdirs infer inline_tests install "
     "install_c_headers instance instantiate instrumentation internal_modules into javascript_files jbuild_version js_of_ocaml "
     "kind language lib lib-available lib-private libexec libexec-private libraries library library_flags library_parameter "
     "link_flags lint locks mdx melange menhir menhir_flags merge_into mld_files mode model modes module module_systems modules "
     "modules_before_stdlib modules_flags name names new_public_name no no_dynlink no_preprocessing none null ocaml "
     "ocaml-config ocaml_bin ocaml_version ocaml_where ocamlc ocamlc_flags ocamllex ocamlopt ocamlopt_flags ocamlyacc odoc "
     "old_public_name only only_sources os_type package packages parameters plugin plugins pps ppx_runtime_libraries preamble "
     "prelude preludes preprocess preprocessor_deps preserve_file_kind private_modules profile project_root promote "
     "public_headers public_name public_names re-export read read-lines read-strings relocatable rocq rocqdep_flags "
     "rocqdoc_flags rocqdoc_footer rocqdoc_header root_module rule runtest_alias runtime_deps sandbox section select "
     "self_build_stubs_archive site sites source_tree sourcemap sourceroot special_builtin_support staged_pps standard stdlib "
     "subdir synopsis system target targets test tests theories timeout toplevel transition true type_description universe "
     "until-clean until_clean using vendored vendored_dirs version virtual_deps virtual_modules wasm_files wasm_of_ocaml "
     "workspace_root wrapped yes"sv, "optional"sv, 0},
    {"Dylan", "dylan", "dylan dyl intr lid"sv, "//", "/*", "*/", "\"'", "", 
     "#all-keys #f #include #key #next #rest #t above afterwards author begin below block by case class cleanup constant "
     "copyright create define domain each-subclass else elseif end exception executable export files finally for from function "
     "generic if in inherited instance keyed-by keyword library local macro method module otherwise required sealed select slot "
     "synopsis then to unless until use using variable version virtual when while"sv, "", 0},
    {"E", "e", "", "#", "", "", "\"'", "", 
     "_ bind break catch continue def else exit extends false finally fn for guards if implements in interface match meta "
     "method null pass pragma return switch thunk to true try var when while"sv, "", 0},
    {"Earthly", "earthly", "/Earthfile"sv, "#", "", "", "\"'", "", 
     "ADD ARG AS BUILD CACHE CMD COMMAND COPY DO ELSE END ENTRYPOINT ENV EXPOSE FINALLY FOR FROM FUNCTION HEALTHCHECK HOST IF "
     "IMPORT IN LABEL LET LOCALLY ONBUILD PIPELINE PROJECT RUN SAVE SHELL TRIGGER TRY USER VERSION VOLUME WAIT WORKDIR"sv, "SET"sv, 8},
    {"EBNF", "ebnf", "ebnf"sv, "", "(*", "*)", "\"", "", "", "", 8},
    {"eC", "ec", "ec eh"sv, "//", "/*", "*/", "\"'", "", 
     "__on_register_module any_object class class_data class_default_property class_designer class_fixed class_no_expansion "
     "class_property database_open dbfield dbindex dbtable define delete dllexport dllimport firewatchers get import incref "
     "isset namespace new new0 private property property_category public register remote renew renew0 set stdcall stopwatching "
     "subclass thisclass typed_object using virtual watch watchable"sv, "NULL bool byte false int64 null nullptr this true uint uint16 uint32 uint64 unichar value"sv, 0},
    {"ECL", "ecl", "ecl eclxml"sv, "//", "/*", "*/", "\"'", "", 
     "__compressed__ all and any apply as assert atmost before best between build buildindex case checkpoint const counter csv "
     "deprecated descend encrypt end endmacro evaluate except exclusive expire export extend fail failcode failmessage failure "
     "false few first flat full function global group header heading hole ifblock import in independent interface joined keep "
     "keydiff keyed keypatch last left limit load loadxml local locale lookup macro many maxcount maxlength module named nocase "
     "noroot noscan nosort not nothor notify of only onwarning opt or outer output overwrite packed parallel partition penalty "
     "persist physicallength pipe priority quote record recovery relationship repeat return right scan self separator "
     "sequential service shared skew skip soapcall sql store stored success terminator thor threshold token transform trim true "
     "type unicodeorder unsorted validate virtual wait when whole wild within xml xpath"sv, "", 1},
    {"EdgeQL", "edgeql", "edgeql esdl"sv, "#", "", "", "\"'", "", "AGGREGATE CONSTRAINT E- EMPTY EXPRESSION FALSE FROM FUNCTION TRUE"sv, "array tuple"sv, 0},
    {"Edje Data Collection", "edje-data-collection", "edc"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"Eiffel", "eiffel", "", "--", "", "", "\"'", "", 
     "across agent alias all as assign attached attribute check class convert create current debug deferred detachable do else "
     "elseif end ensure expanded export external false feature from frozen if inherit inspect invariant like local loop none "
     "note obsolete old once only precursor redefine rename require rescue result retry select separate then true undefine "
     "until variant void when"sv, "", 0},
    {"Elvish", "elvish", "elv"sv, "#", "", "", "\"'", "", "and catch coalesce del elif else finally fn for if or pragma tmp try use var while with"sv, "set"sv, 0},
    {"EmberScript", "emberscript", "em emberscript"sv, "#", "", "", "\"'", "", 
     "Infinity NaN __bind __extends __hasProp __indexOf __slice and arguments as async await break by case catch class const "
     "continue debugger default delete do else enum export extends false finally for from function if implements import in "
     "instanceof interface let loop native new no not null of off on or package private protected public return static super "
     "switch then this throw true try typeof undefined unless until var when while with yes yield"sv, 
     "Array ArrayBuffer Blob Boolean Date Function Int16Array Int32Array Int64Array Int8Array Map Math Number Object Proxy "
     "RegExp Set String Uint16Array Uint32Array Uint64Array Uint8Array WeakMap XMLHttpRequest console document void window"sv, 0},
    {"EQ", "eq", "eq"sv, "//", "/*", "*/", "\"'", "csharp", "", "", 0},
    {"Euphoria", "euphoria", "", "--", "/*", "*/", "\"'", "", 
     "and as break by case constant continue deprecate do else elsedef elsif elsifdef end entry enum exit export fallthru for "
     "function global goto if ifdef include label loop namespace not or override procedure public retry return routine switch "
     "then to type until while with without xor"sv, "atom integer object sequence"sv, 0},
    {"F*", "fstar", "fst fsti"sv, "//", "(*", "*)", "\"", "", 
     "#reset-options #set-options ALL All DIV Div EXN Ex Exn False GHOST GTot Ghost HST Lemma PURE Pure SMTPat SMTPatOr ST "
     "STATE St Stack StackInline Tot True abstract admit and assert assert_norm assume attributes begin by decreases else end "
     "ensures exception exists failwith forall fun function hasEq if in include inline inline_for_extraction irreducible kind "
     "let logic match module mutable new new_effect noeq noextract open private rec reflectable reifiable reify requires squash "
     "synth then total try type unfold unfoldable unopteq val when with"sv, "Type Type0 bool eqtype int nat pos string unit"sv, 0},
    {"Factor", "factor", "factor /.factor-boot-rc /.factor-rc"sv, "!", "", "", "\"'", "", "deprecated final flushable foldable inline recursive"sv, "", 2},
    {"Fancy", "fancy", "fy fancypack /Fakefile"sv, "#", "", "", "\"'", "", "case catch class def finally match retry return return_local try"sv, 
     "Array Block Class Directory Enumerable FalseClass FancyEnumerable FancySpec File Hash Method NilClass Number Object "
     "Package Range Set Stack String Symbol TrueClass Tuple"sv, 0},
    {"Fantom", "fantom", "fan"sv, "//", "/*", "*/", "\"'", "", 
     "abstract as break case catch const continue default do else enum facet false final finally for get if internal is isnot "
     "native null once override private protected public readonly return set static switch throw true try using virtual while"sv, "it super this"sv, 0},
    {"Faust", "faust", "dsp"sv, "//", "/*", "*/", "\"'", "", "component declare environment import inputs letrec library outputs par process prod seq sum with"sv, "", 0},
    {"FIRRTL", "firrtl", "fir"sv, ";", "", "", "\"", "", 
     "Analog AsyncReset Clock Probe RWProbe Reset SInt add and andr asAsyncReset asClock asReset asSInt asUInt assert assume "
     "attach bind cat circuit connect const cover cvt data-type define defname depth div dshl dshr else enablelayer eq "
     "extmodule fflush flip force force_initial formal fprintf geq gt head inline input inst integer_add integer_mul "
     "integer_shl integer_shr intrinsic invalid invalidate is knownlayer layer layerblock leq list_concat lt match mem module "
     "mul mux neg neq new node not of old or orr output pad parameter printf probe propassign public read read-latency "
     "read-under-write reader readwriter reg regreset release release_initial rem rwprobe shl shr skip stop sub tail type "
     "undefined when wire write-latency writer xor xorr"sv, "Integer List UInt bits"sv, 0},
    {"Flix", "flix", "flix"sv, "//", "/*", "*/", "\"'", "", 
     "@Deprecated @Experimental @Internal @Lazy @LazyWhenPure @Parallel @ParallelWhenPure @Skip @Test EqualTo Err GreaterThan "
     "LessThan Nil None Ok Some alias and as case catch checked_cast checked_ecast choose class def discard eff else ematch "
     "enum false fix forA forM forall force foreach from handler if impl import in index inject instance instanceof into lat "
     "lazy let match mod mut namespace new not null or par pquery project psolve pub query redef region rel run sealed select "
     "solve spawn static struct super switch throw trait true try type unchecked_cast unsafe use where with yield"sv, "", 0},
    {"Forth", "forth", "fth 4th forth frt"sv, "\\\\", "( ", ")", "\"'", "", 
     "abort abs accept action-of again ahead align aligned allocate allot also and assembler at-xy base begin begin-structure "
     "bin bl blank blk block buffer bye c! case catch cells char chars close-file cmove code compare constant convert count cr "
     "create create-file cs-pick cs-roll d- dabs decimal defer defer! definitions delete-file depth df! dfalign dfaligned "
     "dfloats dmax dmin dnegate do drop dump dup editor ekey ekey? else emit emit? empty-buffers end-structure endcase endof "
     "environment? erase evaluate execute exit expect f! f- fabs facos facosh falign faligned falog false fasin fasinh fatan "
     "fatan2 fatanh fconstant fcos fcosh fdepth fdrop fdup fexp fexpm1 file-position file-size file-status fill find fliteral "
     "fln flnp1 floats flog floor flush flush-file fmax fmin fnegate forget forth forth-wordlist fover free frot fround fsin "
     "fsincos fsinh fsqrt fswap ftan ftanh fvalue fvariable get-current get-order here hex hold if immediate include-file "
     "included invert key key? leave list literal load loop lshift marker max min mod move ms negate nip of only open-file or "
     "order over pad page parse parse-name pick postpone precision previous query quit read-file read-line recurse refill "
     "rename-file repeat reposition-file represent resize resize-file restore-input roll rot rshift save-buffers save-input scr "
     "search search-wordlist see set-current set-order set-precision sf! sfalign sfaligned sfloats sign sliteral source "
     "source-id space spaces span state swap then throw thru tib to traverse-wordlist true tuck type unloop until unused update "
     "value variable while within word wordlist words write-file write-line xor"sv, "", 1},
    {"FPP", "fpp", "fppi"sv, "@", "", "", "\"'", "", 
     "action active activity always assert async at base block change choice command component connections constant container "
     "cpu default deployment diagnostic dictionary do drop else enter entry enum event exit expand fatal format get group guard "
     "guarded health high hook id if import include initial input instance interface internal locate low machine match module "
     "omit on opcode orange output packet packets param passive phase port priority private product queue queued record recv "
     "red ref reg request resp save send serial severity signal sizeof stack state struct sync system telemetry template "
     "throttle topology type unmatched update warning with yellow"sv, "F32 F64 I16 I32 I64 I8 U16 U32 U64 U8 array bool false set size string text time true"sv, 2},
    {"FreeBASIC", "freebasic", "bi"sv, "'", "", "", "\"", "", 
     "addhandler addressof aggregate alias and andalso ansi as ascending assembly async auto await byref byval call case catch "
     "cbool cbyte cchar cdate cdbl cdec cint class clng cobj compare const continue cshort csng cstr ctype custom declare "
     "default delegate descending dim directcast distinct do each else elseif end endif enum equals erase error event exit "
     "false finally for friend from function get gettype global gosub goto group handles if implements imports in inherits "
     "interface into is isnot iterator join key let lib like loop me mod module mustinherit mustoverride mybase myclass nameof "
     "namespace narrowing new next not notinheritable notoverridable of on operator or orelse out overloads overridable "
     "overrides paramarray partial preserve private property protected public raiseevent readonly redim region removehandler "
     "resume return select shadows shared single skip static step stop structure sub synclock take then throw to true try "
     "trycast typeof unicode until using variant wend when where while widening with withevents writeonly xor yield"sv, "boolean byte char date decimal double integer long nothing object option optional set short string"sv, 1},
    {"Frege", "frege", "fr"sv, "--", "{-", "-}", "\"", "haskell", "", "", 0},
    {"Futhark", "futhark", "fut"sv, "--", "", "", "\"'", "", 
     "_ assert case def do else entry for if import in include let local loop match module open then type val while with"sv, "bool f32 f64 i16 i32 i64 i8 u16 u32 u64 u8"sv, 0},
    {"Game Maker Language", "game-maker-language", "gml"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"GAML", "gaml", "gaml"sv, "//", "/*", "*/", "\"'", "", 
     "action among as ask aspect batch chart control create display do each else equation experiment false global grid gui if "
     "import in init loop model monitor myself nil output parameter parent reflex return self skills species state true type"sv, "", 0},
    {"GAMS", "gams", "gms"sv, "*", "", "", "\"'", "", 
     "abort acronym acronyms alias all and assign binary card diag display else eps eq equation equations file files for free "
     "ge gt if inf le loop lt maximizing minimizing model models na ne negative no not options or ord parameter parameters "
     "positive prod put putpage puttl repeat sameas scalar scalars semicont semiint sets smax smin solve sos1 sos2 sum system "
     "table then until using variable variables while xor yes"sv, "", 3},
    {"GAP", "gap", "gap gi tst"sv, "#", "", "", "\"'", "", 
     "Assert Info IsBound QUIT TryNextMethod Unbind break continue do elif else end fi for function if local od quit rec repeat "
     "return then until while"sv, "BIND_GLOBAL BindGlobal"sv, 0},
    {"GDB", "gdb", "gdb gdbinit"sv, "#", "", "", "\"'", "", "", "", 0},
    {"GDShader", "gdshader", "gdshader gdshaderinc"sv, "//", "/*", "*/", "\"'", "", 
     "PI TAU break case const continue default discard do else false flat for global if in inout instance out render_mode "
     "return shader_type smooth struct switch true uniform varying while"sv, 
     "bool bvec2 bvec3 bvec4 filter_linear filter_linear_mipmap filter_nearest filter_nearest_mipmap float highp hint_albedo "
     "hint_aniso hint_anisotropy hint_black hint_black_albedo hint_color hint_default_black hint_default_white hint_normal "
     "hint_range hint_roughness_a hint_roughness_b hint_roughness_g hint_roughness_gray hint_roughness_normal hint_roughness_r "
     "hint_white int isampler2D isampler2DArray isampler3D ivec2 ivec3 ivec4 lowp mat2 mat3 mat4 mediump repeat_disable "
     "repeat_enable sampler2D sampler2DArray sampler3D samplerCube source_color uint usampler2D usampler2DArray usampler3D "
     "uvec2 uvec3 uvec4 vec2 vec3 vec4 void"sv, 0},
    {"Gemfile.lock", "gemfile-lock", "/Gemfile.lock"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Genero 4gl", "genero-4gl", "4gl"sv, "--", "", "", "\"'", "", 
     "absolute accelerator accept accessorytype action add after all alter and ansi append application as asc ascending ascii "
     "at attribute attributes audit authorization auto avg before begin between bigserial black blink blue bold border bottom "
     "breakpoint buffer buffered by cache call cancel cascade case cast catch century change character check checkmark circuit "
     "clear clipped close cluster collapse column columns command comment commit committed concurrent connect connection "
     "constant constrained constraint construct contextmenu continue control count create cross current cursor cyan cycle "
     "database day dba dbservername dec declare default defaults defaultview defer define delete delimiter desc descending "
     "describe destination detailaction detailbutton dialog dictionary dim dimension dirty disclosureindicator disconnect "
     "display distinct dormant doubleclick down drag_enter drag_finished drag_over drag_start drop dynamic else end error "
     "escape every exclusive execute exists exit expand explain extend extent external false fetch fgl fgl_drawbox field "
     "field_touched file fill finish first flush focusonfield for foreach foreign form format found fraction free from full "
     "function get_fldbuf globals go goto grant green group handler having header help hide hold hour idle if iif image "
     "immediate import in increment index infield initialize inner inout input insert instanceof interface interrupt interval "
     "into invisible is isolation java join keep key label last left length let like limit line lineno lines load locate lock "
     "locks log lstr lvarchar magenta main margin matches max maxcount maxvalue mdy memory menu message middle min minute "
     "minvalue mod mode modify money month name natural navigator nchar need next no nocache nocycle nomaxvalue nominvalue "
     "noorder normal not notfound null numeric nvarchar nvl of off on open options or ord order otherwise out outer output "
     "package page pageno pause percent picture pipe popup precision prepare previous primary print printer printx prior "
     "private privileges procedure program prompt public put quit raise read record recover red references relative release "
     "rename reoptimization repeatable report resource restart retain return returning returns reverse revoke right rollback "
     "rollforward row rowbound rows run savepoint schema screen scroll second select selection sequence serial serial8 session "
     "sfmt share shift show signal sitename skip sleep smallfloat smallint some sort space spaces sql sqlerrmessage sqlerror "
     "sqlstate stability start statistics step stop style subdialog sum synonym table temp terminate then through thru timer "
     "tinyint to today top trailer transaction true truncate trusted try type unbuffered unconstrained underline union unique "
     "units unload unlock up update user using validate values var varchar view wait waiting warning weekday when whenever "
     "where while white window with without wordwrap work wrap xml year yellow yes"sv, 
     "any array bigint boolean byte char date datetime decimal double float int int8 integer option real set short size string "
     "text time"sv, 1},
    {"Genero per", "genero-per", "per"sv, "#", "", "", "\"'", "", 
     "accelerator accelerator2 accelerator3 accelerator4 action actionimage actions actiontext aggregate aggregatetext "
     "aggregatetype alt and attributes auto autohide autonext autoscale avg between black blink blue both button buttonedit "
     "buttontexthidden by canvas center century character characters checkbox class color columns combobox command comment "
     "comments compact completer componenttype compress config content contextmenu control count current cyan database dateedit "
     "datetimeedit day dec default defaults defaultview delimiters disclosureindicator display displayonly doubleclick "
     "downshift dynamic edit email end expandedcolumn false field fixed flipped folder fontpitch form format formonly fraction "
     "green grid gridchildreninparent group hbox height hidden horizontal hour idcolumn image imagecollapsed imagecolumn "
     "imageexpanded imageleaf include initial initializer initialpagesize input instructions interval invisible is isnodecolumn "
     "item items justify key keyboardhint keys label large layout left like lines magenta matches max medium min minheight "
     "minute minwidth money month no noentry noncompress none normal noswipe not noteditable noupdate null numeric options or "
     "orientation packed page parentidcolumn phantom phone picture pixelheight pixels pixelwidth placeholder points precision "
     "program programs progressbar properties queryclear queryeditable radiogroup record red required reverse right sample "
     "schema screen scroll scrollbars scrollgrid search second separator shift sizepolicy slider small smallfloat smallint "
     "spacing spinedit split splitter step stretch stretchcolumns stretchmax stretchmin style sum tabindex table tables tag "
     "textedit through thru timeedit title to today toolbar topmenu tree true type underline unhidable unhidablecolumns "
     "unmovable unmovablecolumns unsizable unsizablecolumns unsortable unsortablecolumns upshift url user validate valuechecked "
     "valuemax valuemin valueunchecked varchar variable vbox verify version vertical wantfixedpagesize wantnoreturns wanttabs "
     "webcomponent where white widget width windows windowstyle wip without wordwrap year yellow yes zerofill"sv, "bigint boolean byte char date datetime decimal double float int integer number real size text timestamp"sv, 1},
    {"Genie", "genie", "", "//", "/*", "*/", "\"'", "", 
     "#elif #else #endif #if abstract and as assert async break case class const construct continue def default delegate delete "
     "do downto dynamic else ensures enum errordomain event except extern false final finally for get if implements in init "
     "inline interface internal is isa lock namespace new not null of or out override owned params pass print private prop "
     "protected public raise raises readonly ref requires return sealed self signal size_t sizeof ssize_t static struct super "
     "to true try typeof uchar ulong unichar unowned uses ushort var virtual volatile weak when while yield"sv, 
     "array bool char dict double float int int16 int32 int64 int8 list long set short string uint uint16 uint32 uint64 uint8 "
     "void"sv, 0},
    {"Gherkin", "gherkin", "feature story"sv, "#", "", "", "\"'", "", 
     "Aber Ability Ac Ach Achtergrond Adott Agus Ak Akkor Alavez Ale Aleshores Allora Alors Als Ama Amennyiben Amikor Amma "
     "Ampak Ananging Ancaq And Angenommen Ansin Antecedentes Antecedents Antonces Apabila Arwedd Atesa Atunci Atès Avast! Aye "
     "B4 BUT Background Baggrund Bagi Bakgrund Bakgrunn Banjur Beispiele Biết Blimey! Blokes Buh But Cal Cand Cando "
     "Característica Ce Cefndir Cenario Cenário Cho Cobber Conditii Condiţii Contesto Contexte Contexto Contoh Crikey Cuan "
     "Cuando Când DEN Dada Dadas Dadena Dadeno Dado Dados Daes Dan Dann Dano Daos Dar Dasar Data Dati Dato Dau Daus De Dengan "
     "Diberi Donada Donat Donitaĵo Dun Duota Dáu EXAMPLZ Eeldades Ef Egenskab Egenskap Ejemplos Eksempler En Enghreifftiau "
     "Entao Entonces Então Entón Entós Epi Escenari Escenario Esempi Et Example Examples Exempel Exemplele Exemples Exemplos "
     "Fakat Feature Fitur Fonctionnalité Forgatókönyv Funcionalidade Funcionalitat Functionalitate Functionaliteit "
     "Funcționalitate Funkcionalitāte Funkcionalnost Funktionalität Funzionalità Fīča Gangway! Gdy Gegeven Gegewe Geçmiş Gitt "
     "Given Givet Givun Grundlage Háttér Həm Ir Ja Jellemző Jeśli Jeżeli Juhtumid Kad Kada Kadar Kai Kaj Když Kemudian Ketika "
     "Keď Khi Kiedy Ko Koga Komence Koncept Kontekst Kontekstas Konteksts Kontext Kui Kuid Kun Lan Le Logo Lorsque Lè MISHUN Ma "
     "Maar Mais Majd Mając Maka Manawa Mas Mate Menawa Mogucnost Mogućnost Mutta Nalika Nalikaning Nanging Nato Nhưng Niin Njuk "
     "No När Når Och Og Oletetaan Omadus Ominaisuus Ond Onda Oraz Osnova Osobina Pak Paraugs Pavyzdžiai Pero Peru Però Piemēri "
     "Podano Pokiaľ Pokud Potem Potom Pozadie Pozadina Pozadí Požadavek Požiadavka Primer Primeri Primjeri Privzeto Pryd "
     "Przykłady Príklady Példák Příklady Quan Quand Quando Raamstsenaarium Regel Regla Regra Rerefons Rule Règle Savybė "
     "Scenarie Scenarij Scenarijai Scenariji Scenarijus Scenario Scenarios Scenariu Scenariusz Scenár Scenārijs Scénario Scénář "
     "Se Sed Senaryo Si Siis Sipoze Situācija Skenario Skica Soit Stel Stsenaarium Szenario Szenariogrundriss Så Tad Tada Tak "
     "Takrat Tapaukset Tapaus Tapausaihio Tapi Taust Tausta Ter Tetapi Tha Then Thurh Thì Toda Togash Un Und Variantai Ve "
     "Vendar Verilir Voorbeelden Và Və WEN Wanneer Wenn When Wtedy Wun Właściwość Ya Yna Zadan Zadani Zadano Zakładając Zaradi "
     "Zatim Założenia"sv, "Date"sv, 8},
    {"Git Commit", "git-commit", "/.gitmessage /COMMIT_EDITMSG"sv, "#", "", "", "\"'", "", "", "", 8},
    {"Godot Resource", "godot-resource", "gdnlib gdns tres tscn /project.godot"sv, ";", "", "", "\"", "", "ExtResource SubResource false true"sv, 
     "AABB Array Basis Color Dictionary NodePath Object PackedByteArray PackedColorArray PackedFloat32Array PackedFloat64Array "
     "PackedInt32Array PackedInt64Array PackedStringArray PackedVector2Array PackedVector2iArray PackedVector3Array "
     "PackedVector3iArray Plane PoolByteArray PoolColorArray PoolIntArray PoolRealArray PoolStringArray PoolVector2Array "
     "PoolVector3Array Quat Quaternion RID Rect2 Rect2i Rect3 String StringName Transform Transform2D Transform3D Vector2 "
     "Vector2i Vector3 Vector3i bool float int"sv, 0},
    {"Golo", "golo", "golo"sv, "#", "", "", "\"'", "", 
     "augment break case catch continue else false finally for foreach if local match null otherwise pimp return then throw "
     "true try when while"sv, "asInterfaceInstance fun print println raise readln"sv, 0},
    {"Goose", "goose", "goose"sv, "//", "/*", "*/", "\"'", "", 
     "as block break const continue defer deprecated else enum export extern false fn for guard if import in let loop match "
     "namespace null pad recursive return reusable root self simd struct thread_fn true type var varint while"sv, "bool f32 f64 i16 i32 i64 i8 u16 u32 u64 u8"sv, 0},
    {"Gosu", "gosu", "gsx vark"sv, "//", "/*", "*/", "\"'", "", 
     "Infinity NaN abstract as break case catch classpath construct continue default delegate do else eval extends false final "
     "finally for foreach function if implements in index internal new null outer override private protected public readonly "
     "represents return static statictypeof super switch this throw transient true try typeas typeis typeof using var while"sv, "block boolean byte char double float int long short void"sv, 0},
    {"Grace", "grace", "grace"sv, "//", "/*", "*/", "\"'", "", "as class def dialect false import inherits is method outer prefix return self super true type var where"sv, "object"sv, 0},
    {"Grammatical Framework", "grammatical-framework", "gf"sv, "--", "", "", "\"", "", 
     "abstract case cat concrete data def flags fun in incomplete instance interface let lin lincat lindef linref of open oper "
     "param pre printname resource table variants where with"sv, "", 0},
    {"GSC", "gsc", "gsc csc gsh"sv, "//", "/*", "*/", "\"'", "", 
     "anim assert assertmsg autoexec break case class classes const constructor continue default destructor do else endon false "
     "for foreach function game if in isdefined level notify private return self switch thread true undefined var vararg wait "
     "waittill waittillframeend waittillmatch while world"sv, "size"sv, 0},
    {"Haml", "haml", "haml haml.deface"sv, "-#", "", "", "\"'", "", "-else -if"sv, "", 8},
    {"Harbour", "harbour", "hb"sv, "//", "/*", "*/", "\"'", "", 
     "ANNOUNCE BREAK CASE DATA DESCEND EACH ELSE ELSEIF END ENDCASE ENDCLASS ENDDO ENDIF ENDPRINT ENDSWITCH EXIT FALSE FIELD "
     "FOR FUNCTION GET HSEEK IF IN INHERIT INIT K_CTRL_END K_CTRL_HOME K_CTRL_LEFT K_CTRL_PGDN K_CTRL_PGUP K_CTRL_RIGHT K_DOWN "
     "K_END K_HOME K_LEFT K_PGDN K_PGUP K_RIGHT K_UP LOCAL LOOP MEMVAR METHOD NEXT OTHERWISE PARAMETERS PICTURE PRIVATE "
     "PROCEDURE PROTECTED PUBLIC REPLACE REQUEST RETURN RREPLACE SAY SEEK SELECT STATIC STEP SWITCH TAG TO TRUE USE VAR WHILE "
     "WITH command define defined elif else endif error field if ifdef ifndef include line pragma require static stdout "
     "translate undef warning xcommand xtranslate"sv, 
     "Any Buffer Cell IoError IoResult Option Path Reader Receiver RefCell Result Seek Sender StrBuf Stream SyncSender Vec "
     "Writer"sv, 0},
    {"HolyC", "holyc", "hc"sv, "//", "/*", "*/", "\"'", "", 
     "ADC ADD AX BP BTS BX CALL CH CMP CS CX DI DS DU16 DU32 DU64 DU8 DX EAX EBP EBX ECX EDI EDX ES ESI ESP FALSE FS GS IMPORT "
     "INC JC JMP JNE JZ LEAVE LOOP MOV NULL OFF ON POP PUSH RAX RBP RBX RCX RDI RDX RET RETF RSI RSP SBB SHL SHR SI SP SS SUB "
     "TEST TRUE U0 XOR _extern _import asm assert break case catch class const continue default define defined do elif else "
     "endif error exe extern final for goto help_index if ifdef ifndef import include inline line noexcept override pragma "
     "public register restrict return sizeof static switch template throw try undef union volatile warning while"sv, "Bool F64 I16 I32 I64 I8 INT U16 U32 U64 U8"sv, 0},
    {"hoon", "hoon", "hoon"sv, "::", "", "", "\"'", "", "", "", 2},
    {"HXML", "hxml", "hxml"sv, "#", "", "", "\"'", "", "", "", 8},
    {"IDL", "idl", "dlm"sv, ";", "", "", "\"", "", 
     "and begin break case common compile_opt continue do else end endcase endelse endfor endforeach endif endrep endswitch "
     "endwhile eq for foreach forward_function function ge goto gt if inherits le lt mod ne not of on_ioerror or pro repeat "
     "switch then until while xor"sv, 
     "a_correlate abs acos adapt_hist_equal alog alog10 amoeba annotate app_user_dir app_user_dir_query arg_present array_equal "
     "array_indices arrow ascii_template asin assoc atan axis bandpass_filter bandreject_filter bar_plot barplot beseli beselj "
     "beselk besely beta bilinear bin_date binary_template bindgen binomial bit_ffs bit_population blas_axpy blk_con box_cursor "
     "breakpoint broyden butterworth bytarr byte byteorder bytscl c_correlate caldat calendar call_external call_function "
     "call_method call_procedure canny catch cd ceil chebyshev check_math chisqr_cvf chisqr_pdf choldc cholsol cindgen cir_3pnt "
     "close clust_wts cluster cluster_tree cmyk_convert color_convert color_exchange color_quan color_range_map colorbar "
     "colorize_sample colormap_applicable colormap_gradient colormap_rotation colortable comfit command_line_args complex "
     "complexarr complexround compute_mesh_normals cond congrid conj constrained_min contour convert_coord convol convol_fft "
     "coord2to3 copy_lun correlate cos cosh cpu cramer create_cursor create_struct create_view crossp crvlength ct_luminance "
     "cti_test cursor curvefit cv_coord cvttobm cw_animate cw_animate_getp cw_animate_load cw_animate_run cw_arcball cw_bgroup "
     "cw_clr_index cw_colorsel cw_defroi cw_field cw_filesel cw_form cw_fslider cw_light_editor cw_light_editor_get "
     "cw_light_editor_set cw_orient cw_palette_editor cw_palette_editor_get cw_palette_editor_set cw_pdmenu cw_rgbslider "
     "cw_tmpl cw_zoom db_exists dblarr dcindgen dcomplex dcomplexarr define_key define_msgblk define_msgblk_from_file defroi "
     "defsysv delvar dendro_plot dendrogram deriv derivsig determ device dfpmin diag_matrix dialog_dbconnect dialog_message "
     "dialog_pickfile dialog_printersetup dialog_printjob dialog_read_image dialog_write_image digital_filter dilate dindgen "
     "dissolve dist distance_measure dlm_load dlm_register doc_library double draw_roi edge_dog efont eigenql eigenvec ellipse "
     "elmhes emboss empty enable_sysrtn eof erase erf erfc erfcx erode errorplot errplot estimator_filter execute exit exp "
     "expand expand_path expint extrac extract_slice f_cvf f_pdf factorial fft file_basename file_chmod file_copy file_delete "
     "file_dirname file_expand_path file_info file_lines file_link file_mkdir file_move file_poll_input file_readlink file_same "
     "file_search file_test file_which filepath findgen finite fix flick float floor flow3 fltarr flush format_axis_values "
     "free_lun fstat fulstr funct fv_test fx_root fz_roots gamma gamma_ct gauss2dfit gauss_cvf gauss_pdf gauss_smooth gaussfit "
     "gaussian_function gaussint get_drive_list get_dxf_objects get_kbrd get_login_info get_lun get_screen_size getenv "
     "getwindows greg2jul grid3 grid_input grid_tps griddata gs_iter h5_browser h5_close h5_create h5_get_libversion h5_open "
     "h5_parse h_eq_ct h_eq_int hanning hash heap_free heap_gc heap_nosave heap_refcount heap_save help hilbert hist_2d "
     "hist_equal histogram hls hough hqr hsv i18n_multibytetoutf8 i18n_multibytetowidechar i18n_utf8tomultibyte "
     "i18n_widechartomultibyte i_beta ibeta icontour iconvertcoord idelete identity idl_base64 idl_validname idlexbr_assistant "
     "idlitsys_createtool iellipse igamma igetcurrent igetdata igetid igetproperty iimage image image_cont image_statistics "
     "imaginary imap indgen int_2d int_3d int_tabulated intarr interpol interpolate interval_volume invert ioctl iopen iplot "
     "ipolygon ipolyline iputdata ir_filter iregister ireset iresolve irotate isa isave iscale isetcurrent isetproperty ishft "
     "isocontour isosurface isurface itext itranslate ivector ivolume izoom journal json_parse json_serialize jul2greg julday "
     "keyword_set krig2d kurtosis kw_test l64indgen la_choldc la_cholmprove la_cholsol la_determ la_eigenproblem la_eigenql "
     "la_eigenvec la_elmhes la_gm_linear_model la_hqr la_invert la_least_square_equality la_least_squares la_linear_equation "
     "la_ludc la_lumprove la_lusol la_svd la_tridc la_trimprove la_triql la_trired la_trisol label_date label_region ladfit "
     "laguerre laplacian least_squares_filter leefilt legend legendre linbcg lindgen linfit linkimage list ll_arc_distance "
     "lmfit lmgr lngamma lnp_test loadct locale_get logical_and logical_or logical_true lon64arr lonarr long long64 lsode "
     "lu_complex ludc lumprove lusol m_correlate machar make_array make_dll make_rt map map_2points map_continents map_grid "
     "map_image map_patch map_proj_forward map_proj_image map_proj_info map_proj_init map_proj_inverse map_set mapcontinents "
     "mapgrid matrix_multiply matrix_power max md_test mean mean_filter meanabsdev median memory mesh_clip mesh_decimate "
     "mesh_issolid mesh_merge mesh_numtriangles mesh_obj mesh_smooth mesh_surfacearea mesh_validate mesh_volume message min "
     "min_curve_surf mk_html_help modifyct moment morph_close morph_distance morph_gradient morph_hitormiss morph_open "
     "morph_thin morph_tophat multi n_elements n_params n_tags newton noise_hurl noise_pick noise_scatter noise_slur norm "
     "obj_class obj_destroy obj_hasmethod obj_isa obj_new obj_valid objarr on_error online_help open oplot oploterr p_correlate "
     "parse_url particle_trace path_cache path_sep pcomp plot plot3d plot_3dbox plot_field ploterr plots pnt_line point_lun "
     "polar_contour polar_surface polarplot"sv, 1},
    {"IGOR Pro", "igor-pro", "ipf"sv, "//", "/*", "*/", "\"'", "", 
     "#define #else #endif #if #include #pragma End EndMacro Function Macro Menu Structure break case catch continue default "
     "display do duplicate else elseif endfor endif endstructure endswitch endtry for if make return static string strswitch "
     "switch try variable wave while"sv, "", 0},
    {"IL Assembly", "il-assembly", "il"sv, "//", "/*", "*/", "\"'", "", 
     "abstract aggressiveinlining ansi assembly at auto autochar beforefieldinit beq bge bgt ble blt br brfalse brtrue "
     "bytearray call calli callvirt cil compilercontrolled constrained default endfault endfilter endfinally enum explicit "
     "extends extern famandassem family famorassem final forwardref hidebysig implements in init initonly instance interface "
     "internalcall jmp leave literal managed marshal modopt modreq nested newslot no noinlining notserialized nullref opt out "
     "pinvokeimpl private privatescope public readonly ret rethrow rtspecialname runtime sealed sequential serializable "
     "specialname static switch synchronized tail throw unaligned unicode unmanaged vararg virtual volatile"sv, 
     "bool char class float32 float64 int int16 int32 int64 int8 native object string typedref unsigned valuetype void"sv, 0},
    {"ImageJ Macro", "imagej-macro", "ijm"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"Imba", "imba", "imba"sv, "#", "", "", "\"'", "", 
     "@access @api @async @attribute @augments @borrows @bubbles @callback @chainable @classdesc @code @config @const @constant "
     "@constructor @constructs @copyright @default @defaultvalue @define @desc @dict @emits @enum @event @export @exports "
     "@extends @extension @extension_for @extensionfor @external @externs @file @fileoverview @final @fires @for @func "
     "@function @generator @global @hideconstructor @host @ignore @implements @implicitCast @inheritDoc @inner @instance "
     "@interface @internal @kind @lends @license @linkcode @linkplain @listens @main @member @memberof @memberof! @mixes @mixin "
     "@mixins @modifies @module @namespace @noalias @nocollapse @nocompile @nosideeffects @override @overview @package @polymer "
     "@polymerBehavior @preserve @protected @public @readOnly @record @required @requires @static @struct @submodule @summary "
     "@suppress @this @tutorial @typedef @unrestricted @uses @var @variation @virtual @writeOnce @yield @yields Hz Infinity NaN "
     "abstract aliceblue and antiquewhite aqua aquamarine as at attr augment await azure beige bisque black blanchedalmond blue "
     "blueviolet break brown burlywood cadetblue catch ch chartreuse chocolate class cm const constant constructor continue "
     "coral cornflowerblue cornsilk crimson css currentColor cyan darkblue darkcyan darkgoldenrod darkgray darkgreen darkgrey "
     "darkkhaki darkmagenta darkolivegreen darkorange darkorchid darkred darksalmon darkseagreen darkslateblue darkslategray "
     "darkslategrey darkturquoise darkviolet declare deeppink deepskyblue def deg delete dimgray dimgrey do dodgerblue dpcm dpi "
     "dppx elif else em end event ex export extend external false file finally firebrick floralwhite for forestgreen fr from "
     "fuchsia function gainsboro get ghostwhite global gold goldenrod grad gray green greenyellow grey hg honeydew hotpink if "
     "import in indianred indigo interface is isa isnt ivory kHz khaki lavender lavenderblush lawngreen lemonchiffon let lg lg- "
     "lightblue lightcoral lightcyan lightgoldenrodyellow lightgray lightgreen lightgrey lightpink lightsalmon lightseagreen "
     "lightskyblue lightslategray lightslategrey lightsteelblue lightyellow lime limegreen linen local magenta maroon md md- "
     "mediumaquamarine mediumblue mediumorchid mediumpurple mediumseagreen mediumslateblue mediumspringgreen mediumturquoise "
     "mediumvioletred member midnightblue mintcream mistyrose mixin mm moccasin module mozmm ms namespace navajowhite navy new "
     "no null of oldlace olive olivedrab or orange orangered orchid palegoldenrod palegreen paleturquoise palevioletred "
     "papayawhip pc peachpuff peru pink plum powderblue private prop protected pt public purple px rad rebeccapurple red rem "
     "rescue return rosybrown round royalblue saddlebrown salmon sandybrown scoped seagreen seashell self sienna silver skyblue "
     "slateblue slategray slategrey sm sm- snow springgreen start static steelblue struct super switch tag tan teal then this "
     "thistle throw to tomato transparent true try turn turquoise typedef typeof undefined unless until vh violet vmax vmin vw "
     "wheat when while white whitesmoke yellow yellowgreen yes yield"sv, "set"sv, 0},
    {"ImHex Pattern Language", "imhex-pattern-language", "hexpat"sv, "//", "/*", "*/", "\"'", "", 
     "addressof as be bitfield break catch const continue else enum false fn for from if import in match namespace null out "
     "padding parent ref return sizeof struct this true try typenameof union using while"sv, 
     "auto bool char char16 double float s128 s16 s24 s32 s48 s64 s8 s96 signed str u128 u16 u24 u32 u48 u64 u8 u96 unsigned"sv, 0},
    {"Inform 7", "inform-7", "ni i7x"sv, "", "[", "]", "\"'", "", 
     "animal are backdrop closed container door gender inside is kind locked man of open person room rule say scenery supporter "
     "thing understand woman"sv, "", 9},
    {"Ink", "ink", "ink"sv, "//", "/*", "*/", "\"'", "", "CONST EXTERNAL INCLUDE VAR else false ref return true"sv, "LIST"sv, 8},
    {"Inno Setup", "inno-setup", "iss isl"sv, ";", "", "", "\"", "", 
     "aa ab admin ae af afterinstall aftermyproginstall ak allowunsafefiles am an append ar as auto av ay az ba be "
     "beforeinstall beforemyproginstall beveledlabel bg bh bi binary bm bn bo br bs bzip ca ce ch check checkablealone "
     "checkedonce claqua clblack clblue clfuchsia clgray clgreen cllime clmaroon clnavy clolive closeonexit clpurple clred "
     "clsilver clteal clwhite clyellow co compact comparetimestamp compiler components confirmoverwrite cr createallsubdirs "
     "createkeyifdoesntexist createonlyiffileexists createvalueifdoesntexist cs cu current custom cv cy da de "
     "deleteafterinstall deletekey deletevalue description desktopicon destdir destname dirifempty disableappenddir "
     "disablenouninstallwarning dontcloseonexit dontcopy dontcreatekey dontinheritcheck dontmergeduplicatefiles "
     "dontverifychecksum dv dword dz ee el en eo es et eu exclusive expandsz external fa fast ff fi filename files "
     "filesandordirs fixed fj flags fo foldershortcut fontisnttruetype fr full fy ga gacinstall gd gl gn gu gv ha he help hi "
     "hidewizard ho hr ht hu hy hz ia ia64 id ie ig ignoreversion ii ik io is iscustom isreadme it iu ja jv ka kg ki kj kk kl "
     "km kn ko kr ks ku kv kw ky la languages lb lefttoright lg li ln lo locale lowest lt lu lv lzma lzma2 main max "
     "messagesfile mg mh mi mk ml mn modify mr ms mt multisz my myappname myappvername mydescription na name nb nd ne new ng nl "
     "nn no nocompression noencryption noerror none noregerror normal nowait nr nv ny oc oj om onlyifdoesntexist or os "
     "overwrite overwritereadonly pa parameters pi pl postinstall poweruser preservestringtype preventpinning program "
     "promptifolder ps pt qt qu qword read readexec readme recursesubdirs regserver regtypelib replacesameversion restart "
     "restartreplace rg rm rn ro root ru runascurrentuser runasoriginaluser runhidden runminimized rw sa sc sd se "
     "setntfscompression sg sharedfile shellexec si sk skipifdoesntexist skipifnotsilent skipifsilent skipifsourcedoesntexist "
     "sl sm sn so solidbreak sortfilesbyextension sortfilesbyname source sq sr ss st statusmsg su subkey sv sw ta te tg th ti "
     "tk tl tn to toptobottom touch tr ts tt tw ty type types ug uilanguage uk ultra unchecked uninsalwaysuninstall "
     "uninsclearvalue uninsdeleteentry uninsdeletekey uninsdeletekeyifempty uninsdeletesection uninsdeletesectionifempty "
     "uninsdeletevalue uninsneveruninstall uninsnosharedfileprompt uninsremovereadonly uninsrestartdelete uninstalliconfile "
     "uninstalliconname uninstallstyle unsetntfscompression ur useapppaths uz valuedata valuename valuetype ve vi vo wa "
     "waituntilidle waituntilterminated wizardsmallimagebackcolor wizardstyle wo workingdir x64 x86 xh yes yi yo zh zip"sv, "string"sv, 1},
    {"Io", "io", "io"sv, "//", "/*", "*/", "\"'", "", 
     "FALSE NO NULL Nil Null TRUE YES and break continue do false for foreach if ifFalse ifTrue ifTrueIfFalse loop nil null or "
     "parent proto protos return reverseForeach self sender target true while"sv, "map"sv, 0},
    {"Ioke", "ioke", "ik"sv, ";", "", "", "\"", "", 
     "after around asText availableRestarts become! before bind break case cell cell? cellDescriptionDict cellNames cellOwner "
     "cellOwner? cellSummary cells cond continue derive destructuring dict do documentation ensure error! eval findRestart for "
     "freeze! frozen? genSym handle hash identity if in? inspect invokeRestart is? kind kind? let list loop message mimic "
     "mimic! mimics mimics? notice prependMimic! print println removeAllMimics! removeCell! removeMimic! rescue restart return "
     "same? send set signal! stackTraceAsText thaw! undefineCell undefineCell! uniqueHexId unless until use warn! while with"sv, 
     "AndCombiner Arity Aspects Assignment Base BaseBehavior Boolean Call Case Condition Conditions DateTime DefaultMacro "
     "DefaultMethod DefaultSyntax Definitions Dict Else FileSystem FlowControl Ground Handler Hook IO Internal IokeGround "
     "LexicalBlock LexicalMacro List Literals Message Method Mixins NAndCombiner NOrCombiner NativeMethod NotCombiner Number "
     "OrCombiner Origin Pair Pointcut Range Reflection Reflector Regexp Rescue Restart Runtime Sequence Set Struct Symbol "
     "System Text Tuple XOrCombiner"sv, 0},
    {"Isabelle", "isabelle", "thy"sv, "", "(*", "*)", "\"", "", 
     "ML ML_file ML_prf SML_export SML_file SML_import abbreviation adhoc_overloading also and apply apply_end apply_trace "
     "approximate arities assume assumes atom_decl attach attribute_setup avoids ax_specification axiomatization back begin "
     "binder binds bnf bnf_axiomatization boogie_file bundle by c_defs c_types cartouche case case_of_simps checking class "
     "class_instance class_relation classes classrel codatatype code_abort code_class code_const code_datatype code_identifier "
     "code_include code_instance code_module code_modulename code_monad code_pred code_printing code_reflect code_reserved "
     "code_type coinductive coinductive_set congs constant constrains consts context corollary cpodef crunch crunch_ignore "
     "datatype datatype_compat datatype_new datatype_new_compat datatypes declaration declare def default_sort defer "
     "defer_recdef defines defining definition defs domain domain_isomorphism domaindef done end enriched_type equivariance "
     "export_code extract extract_type file finally fix fixes fixrec for free_constructors from fun fun_cases function "
     "functions functor guess have hence hide_class hide_const hide_fact hide_type hints hoarestate identifier if "
     "import_const_map import_file import_tptp import_type_map imports in include includes including inductive inductive_cases "
     "inductive_set inductive_simps infix infixl infixr install_C_file install_C_types instance instantiation interpret "
     "interpretation is judgment keywords lazy lemma lemmas let lift_definition lifting_forget lifting_update local_setup "
     "locale memsafe method_setup module_name monos moreover morphisms next nitpick_params no_adhoc_overloading no_discs_sels "
     "no_notation no_syntax no_translations no_type_notation nominal_datatype nominal_function nominal_inductive "
     "nominal_inductive2 nominal_primrec nominal_termination nonterminal notation note notepad notes obtain obtains open oracle "
     "output overloaded overloading parametric parse_ast_translation parse_translation partial_function pcpodef "
     "permanent_interpretation permissive pervasive prefer presume primcorec primcorecursive primrec primrec_new "
     "print_ast_translation print_translation proof qed quickcheck_generator quickcheck_params quotient_definition "
     "quotient_type realizability realizers recdef recdef_tc record refute_params rep_compat rep_datatype schematic_corollary "
     "schematic_lemma schematic_theorem setup setup_lifting show shows simproc_setup simps_of_case sledgehammer_params "
     "smt2_status spark_end spark_open spark_open_siv spark_open_vcg spark_proof_functions spark_types spark_vc specification "
     "statespace structure subclass sublocale syntax syntax_declaration term_cartouche termination text text_cartouche text_raw "
     "then theorem theorems theory thus translations txt txt_raw type_class type_constructor type_notation type_synonym "
     "typed_print_translation typedecl typedef ultimately unchecked unfolding unsafe using where with wpc_setup "
     "wrap_free_constructors write"sv, 
     "ML_command ML_val class_deps code_deps code_thms display_drafts find_consts find_theorems find_unused_assms full_prf help "
     "locale_deps nitpick pr prf print_ML_antiquotations print_abbrevs print_antiquotations print_attributes print_binds "
     "print_bnfs print_bundles print_case_translations print_cases print_claset print_classes print_codeproc print_codesetup "
     "print_coercions print_commands print_context print_defn_rules print_dependencies print_facts print_induct_rules "
     "print_inductives print_interps print_locale print_locales print_methods print_options print_orders print_quot_maps "
     "print_quotconsts print_quotients print_quotientsQ3 print_quotmapsQ3 print_rules print_simpset print_state print_statement "
     "print_syntax print_term_bindings print_theorems print_theory print_trans_rules prop pwd quickcheck refute sledgehammer "
     "smt_status solve_direct spark_status term thm thm_deps thy_deps try try0 typ unused_thms value values values_prolog "
     "welcome"sv, 0},
    {"Isabelle ROOT", "isabelle-root", "/ROOT"sv, "", "(*", "*)", "\"", "", 
     "browser_info chapter condition description directories document document_files document_graph document_output "
     "document_variants eta_contract false files global global_theories goals_limit in names_long names_short names_unique "
     "options pretty_margin print_mode quick_and_dirty session sessions show_brackets show_consts show_main_goal "
     "show_question_marks show_sorts show_types skip_proofs theories thy_output_break thy_output_display thy_output_indent "
     "thy_output_modes thy_output_quotes thy_output_source timeout true"sv, "", 0},
    {"J", "j", "ijs"sv, "NB.", "", "", "\"'", "", 
     "assert break case catch catchd catcht continue do else elseif end fcase for if return select throw try while whilst"sv, "", 0},
    {"Jac", "jac", "jac"sv, "//", "/*", "*/", "\"'", "", 
     "BR BUG Br FIXME FR False HACK NOTE None RB RF TODO True XXX abst app as async by can cl class comptime def defer deleter "
     "dyn edge entry enum for from getter glob graph has here imm impl import in include init lambda layer layers lin mut na "
     "node obj own package postinit priv props prot protect pub rB root run self sem serve setter ship space spaces struct "
     "super sv tail test type union visitor walker where while with"sv, "metaclass"sv, 0},
    {"Jai", "jai", "jai"sv, "//", "/*", "*/", "\"'", "", 
     "#Context #add_context #align #as #asm #assert #bake #bake_arguments #bake_constants #bytes #caller_code #caller_location "
     "#char #code #compile_time #compiler #complete #dump #elsewhere #exists #expand #file #filepath #foreign_library "
     "#foreign_system_library #if #ifx #import #insert #intrinsic #load #modify #module_parameters #must #no_abc #no_alias "
     "#no_aoc #no_debug #no_padding #no_reset #place #placeholder #procedure_name #procedure_of_call #program_export #run "
     "#runtime_support #scope_export #scope_file #scope_module #specified #string #symmetric #this #through #type "
     "#type_info_none #unshared #v2 Code Type break case cast context continue defer else enum enum_flags false for "
     "for_expansion if ifx inline main no_inline null operator push_context remove return s16 s32 s64 s8 struct temp then true "
     "union using while xx"sv, "bool float float32 float64 int string u16 u32 u64 u8 void"sv, 0},
    {"Jasmin", "jasmin", "", ";", "", "", "\"", "", 
     "Double Float Integer Long Null Object Top Uninitialized UninitializedThis aaload aastore abstract aconst_null all aload "
     "aload_0 aload_1 aload_2 aload_3 aload_w anewarray annotation areturn arraylength astore astore_0 astore_1 astore_2 "
     "astore_3 astore_w athrow baload bastore bipush breakpoint bridge caload castore checkcast class d2f d2i d2l dadd daload "
     "dastore dcmpg dcmpl dconst_0 dconst_1 ddiv default dload dload_0 dload_1 dload_2 dload_3 dload_w dmul dneg drem dreturn "
     "dstore dstore_0 dstore_1 dstore_2 dstore_3 dstore_w dsub dup dup2 dup2_x1 dup2_x2 dup_x1 dup_x2 enum f2d f2i f2l fadd "
     "faload fastore fcmpg fcmpl fconst_0 fconst_1 fconst_2 fdiv field final fload fload_0 fload_1 fload_2 fload_3 fload_w fmul "
     "fneg fpstrict frem freturn from fstore fstore_0 fstore_1 fstore_2 fstore_3 fstore_w fsub getfield getstatic goto goto_w "
     "i2b i2c i2d i2f i2l i2s iadd iaload iand iastore iconst_0 iconst_1 iconst_2 iconst_3 iconst_4 iconst_5 iconst_m1 idiv "
     "if_acmpeq if_acmpne if_icmpeq if_icmpge if_icmpgt if_icmple if_icmplt if_icmpne ifeq ifge ifgt ifle iflt ifne ifnonnull "
     "ifnull iinc iinc_w iload iload_0 iload_1 iload_2 iload_3 iload_w imul ineg inner instanceof int2byte int2char int2short "
     "interface invisible invisibleparam invokedynamic invokeinterface invokenonvirtual invokespecial invokestatic "
     "invokevirtual ior irem ireturn is ishl ishr istore istore_0 istore_1 istore_2 istore_3 istore_w isub iushr ixor jsr jsr_w "
     "l2d l2f l2i ladd laload land lastore lcmp lconst_0 lconst_1 ldc ldc2_w ldc_w ldiv lload lload_0 lload_1 lload_2 lload_3 "
     "lload_w lmul lneg locals lookupswitch lor lrem lreturn lshl lshr lstore lstore_0 lstore_1 lstore_2 lstore_3 lstore_w lsub "
     "lushr lxor method monitorenter monitorexit multianewarray native new newarray nop offset outer pop pop2 private protected "
     "public putfield putstatic ret ret_w return saload sastore signature sipush stack static swap synchronized synthetic "
     "tableswitch to transient use using varargs visible visibleparam volatile"sv, "", 0},
    {"JCL", "jcl", "jcl"sv, "//*", "", "", "\"'", "", 
     "cntl command dd else endctl endif include jcllib jobparam message netacct notify output pend priority proc route set "
     "setup signoff then xeq xmit"sv, "", 1},
    {"JFlex", "jflex", "flex jflex"sv, "//", "/*", "*/", "\"'", "", 
     "%abstract %apiprivate %buffer %byaccj %caseless %char %class %column %ctorarg %cup %cup2 %cupdebug %cupsym %debug %eof "
     "%eofclose %eofthrow %eofval %extends %final %full %function %ignorecase %implements %include %init %initthrow "
     "%inputstreamctor %int %integer %intwrap %line %no-warn %no_suppress_warnings %notunix %pack %public %scanerror "
     "%standalone %state %suppress %throws %token_size_limit %type %unicode %warn %yyeof %yylexthrow import package"sv, "", 0},
    {"Jinja", "jinja", "jinja j2 jinja2"sv, "", "{#", "#}", "\"'", "", "False None True _ and as else false if import in is none not or recursive reversed scoped true"sv, "block forloop loop super"sv, 0},
    {"Jison", "jison", "jison"sv, "//", "/*", "*/", "\"'", "", 
     "%code %debug %ebnf %empty %epsilon %import %include %left %nonassoc %options %parse-param %parser-type %prec %right "
     "%start %token EOF error false init required true"sv, "", 0},
    {"Jison Lex", "jison-lex", "jisonlex"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"Jolie", "jolie", "ol iol"sv, "//", "/*", "*/", "\"'", "", 
     "Aggregates Interfaces Java JavaScript Jolie Location OneWay Protocol Redirects RequestResponse aggregates cH comp "
     "concurrent constants courier cset csets define else embedded execution extender false for foreach forward global if "
     "include init inputPort install instanceof interface interfaces is_defined location main nullProcess outputPort protocol "
     "provide raw redirects scope sequential service single synchronized throw throws true type undef until while"sv, "any bool double int long string void"sv, 0},
    {"KakouneScript", "kakounescript", "kak /kakrc"sv, "#", "", "", "\"'", "", 
     "black blue bright-black bright-blue bright-cyan bright-green bright-magenta bright-red bright-white bright-yellow "
     "buf_line_count buffile buflist bufname client client_list client_pid completions config cursor_byte_offset "
     "cursor_char_column cursor_char_value cursor_column cursor_display_column cursor_line cyan default false green history "
     "history_id int-list line-specs magenta modified no range-specs red regex runtime selection selection_desc "
     "selection_length selections selections_char_desc selections_desc selections_length session str-list str-to-str-map true "
     "uncommitted_modifications user_modes version white window_height window_range window_width yellow yes"sv, "bool buffer current global int str timestamp window"sv, 0},
    {"KCL", "kcl", "k /kcl.mod.lock"sv, "#", "", "", "\"'", "", 
     "False None True Undefined all and as assert check elif else filter for if import in is lambda mixin not or protocol rule "
     "schema type"sv, "any bool float int map str"sv, 0},
    {"KerboScript", "kerboscript", "ks"sv, "//", "/*", "*/", "\"'", "", 
     "abort addons airspeed all allwaypoints alt altitude and angularmomentum angularvel angularvelocity apoapsis at black blue "
     "body brakes break chutes commrange config cyan else encounter eta facing false for from function gear geoposition global "
     "green heading if in latitude legs lights local longitude magenta mapview mass maxthrust nextnode north not obt on or "
     "panels parameter periapsis pi preserve print prograde purple rcs readjson red retrograde rgb rgba sas sensor sessiontime "
     "ship soi srfprograde srfrerograde status steering surfacespeed target terminal then throttle true until up velocity "
     "version verticalspeed vesselname volume waypoint wheelsteering wheelthrottle when white writejson yellow"sv, "direction latlng lexicon list queue range stack time vector"sv, 1},
    {"KerML", "kerml", "kerml"sv, "//", "/*", "*/", "\"'", "", 
     "about abstract accept action actor after alias all allocate allocation analysis and as assert assign assoc assume at "
     "attribute behavior bind binding by calc case chain chains choice class classifier comment composite concern conjugate "
     "conjugates conjugation connect connection connector const constant constraint crosses datatype decide deep def default "
     "defined dependency derived differences disjoining disjoint do doc done else end entry enum event exhibit exit expose expr "
     "false feature featured featuring filter first flow for fork frame from function hastype history if implies import in "
     "include individual inout interaction interface intersects inv inverse inverting istype item join junction language "
     "library locale loop member merge message meta metaclass metadata multiplicity namespace new nonunique not null objective "
     "occurrence of or ordered out package parallel part perform port portion predicate private protected public redefines "
     "redefinition ref references render rendering rep require requirement return satisfy send shallow snapshot specialization "
     "specializes stakeholder standard state step struct subclassifier subject subset subsets subtype succession terminate then "
     "timeslice to transition true type typed typing unions until use var variant variation verification verify via view "
     "viewpoint when while xor"sv, "bool"sv, 0},
    {"KiCad Layout", "kicad-layout", "kicad_pcb kicad_mod kicad_wks /fp-lib-table"sv, ";", "", "", "\"", "", "false fp_lib_table kicad_pcb kicad_sch layers module no page_layout sym_lib_table true yes"sv, "", 0},
    {"KRL", "krl", "krl"sv, "//", "/*", "*/", "\"'", "", 
     "abs_accur_state acc_car accu_state adap_acc adat adv_t_type and anin anout apo_mode_t apo_typ ari_typ asycancel asycont "
     "async_state asyptp asys asystop aus aux_pt_mode aux_pt_values ax_slave_type axbox axesmask_info axis axis_cal axis_inc "
     "axis_of_coordinates b_and b_exor b_not b_or bas_command bas_type basis_sugg_t bin_parity_t bin_type bool_typ box boxmode "
     "boxstatesafein boxstatesafeout brake_state braketest_time_info buff_mode_t bus c_dis c_ori c_ptp c_spl c_vel ca "
     "call_stack cancel_psync_e case case_sense_t cause_t cir circ circ_mode circ_rel circ_type cmd_stat command_retr con "
     "condstop_para confirm const constvel_para cont continue control_parameter coop_krc coop_update_t correction_struc cosys "
     "cp cp_statmon cp_vel_type ctrl_in_t ctrl_out_t cylinder decl def default defdat deffct delay delta_workspace deri_exax "
     "deri_struc deri_vector device dhart diagopt_t diagpar_t dig_out_type digin digincode dir_typ direction disable "
     "display_var distance do e3axis e3pos e6axis e6pos eax eco_level ediagstate ediagwritemode ein eko_mode ekrlmsgtype else "
     "emd_struc emstop emstop_path emt_mode enable enddat endfct endfor endif endloop endskip endspline endswitch endwhile "
     "energy_config_state_t energy_data_struc energy_measuring_struc energy_module_struc enum error_t esys et_ax ex_kin exit "
     "exor ext_ipo_mode ext_mod_t extended_ret false fct_in_t fct_out_t fdat for force_val_struc fra frame funct_type global "
     "goto grp_sugg_t grp_typ grp_types halt hdat hpu_key_val ibgn_command ibs_mode_typ ibszangentyp ident_state if import "
     "individual_mames inertia installed_motion_modes int_info int_typ_e integration_mode iobus_info_t ipo_m_t ipo_mode is "
     "jerk_struc kcir kcp_type keymove kinclass klin kollisionsdaten krl_bp_t krlmsg_t krlmsgdlgsk_t krlmsgopt_t krlmsgpar_t "
     "krlmsgpartype_t laser_mode last_ibs_typ ldat ldc_ereaction ldc_eresult ldc_reaction lin lin_rel load loop loop_axis_inc "
     "machine_def_t machine_frame_t machine_tool_t main_axis maximum maxtool mbw_error mbw_para_offset mbw_para_target "
     "mbw_result md_state memory_info minimum mode_move mode_op model_type modus_t motion_mode move_emi move_state move_types "
     "msg_prm_typ msg_t msg_typ msgbuf_t msgbufmsgtype_t not odat off on on_error_proceed on_off_typ onstart opc_par_bool_t "
     "opc_par_int_t opc_par_real_t opc_par_string_t or ori_type out_modetype out_sugg_t p00_command p_last_info pathtime_struc "
     "pdat pos pos_axis powermodul prio pro_io_t pro_ip pro_mode pro_state prog_info prog_int_e prog_status ptp ptp_rel "
     "ptp_spline public rdc_fs_state recovery_pose remote_ctrl_mode repeat req_status resume ret_c_psync_e return rob_stop_t "
     "rotsys rw_mam_file rw_rdc_file s_command s_pair_slct scirc scirc_rel seek_mode_t ser servopara sig_state sigdtyp siginf "
     "sigtyp slave_axis_inc slin slin_rel spin spl spl_fctctrl spl_fctdef spl_rel spl_tech spl_tech_bound spl_tech_map "
     "spl_techfct spl_techfct_mode spl_techsys spl_vel_mode spl_vel_restr_struc spline spline_para_variant spo_reaction "
     "spot_sugg_t spot_type spreadstartpolicy sps_prog_type sptp sptp_rel ssb_active_t state_t step_enum stop stopmess "
     "strike_out_components strike_out_struc struc subtype supply_voltage sw_onoff switch synctype sys_vars t_cs t_fb_state "
     "target_pt_mode target_pt_values target_status tech techangle techclass techcps techfct techfctctrl techgeoref techmode "
     "techsys tension_struc then timer_actiontype tm_sugg_t to torqlimitparam tqm_tqdat_t trace trace_mode trace_state transsys "
     "trigger trigger_para trigger_up_type trpspin true until var_state var_type vector verr_typ verrcheck_t vmcontrol_s "
     "vmdirection vmerror vmoffoption vmparam vmparam_pull vmparam_push vmpull vmredundancy_s vmselection_s vmstate vmstrategy "
     "vw_command vw_mpara_typ vw_user_cmd wait wait_cmd_e waittype when while with wrist_axis ws_config ws_reference ws_state "
     "ydat zangenbedingung zangentyp"sv, "bool channel char date ext extfct extfctp extp int real signal"sv, 1},
    {"Kusto", "kusto", "kql"sv, "//", "/*", "*/", "\"'", "", 
     "and as between bool by consume contains containscs count date datetime distinct evaluate extend facet filter find fork "
     "getschema has int invoke join limit long lookup make-series mv-apply mv-expand notcontains notcontainscs on or order "
     "parse parse-kv parse-where partition print project project-away project-keep project-rename project-reorder range real "
     "reduce regex render sample sample-distinct scan search serialize sort startswith string summarize take time top "
     "top-hitters top-nested typeof union where"sv, "", 0},
    {"kvlang", "kvlang", "kv"sv, "#", "", "", "\"'", "", "Color Rectangle app args canvas rgb rgba root self"sv, "", 0},
    {"Langium", "langium", "langium"sv, "//", "/*", "*/", "\"'", "", 
     "assoc current entry extends false fragment grammar hidden import infer infers infix interface left on returns right "
     "terminal true type with"sv, "", 0},
    {"Lark", "lark", "lark"sv, "//", "/*", "*/", "\"'", "", "%declare %extend %ignore %import %override"sv, "", 0},
    {"Lasso", "lasso", "lasso las lasso8 lasso9"sv, "//", "/*", "*/", "\"'", "", "all data false full global local minimal none require true var variable void"sv, 
     "array boolean bytes currentcapture date decimal duration givenblock inherited integer keyword list locale map null pair "
     "queue self set stack staticarray string tag xml"sv, 1},
    {"Leo", "leo", "leo"sv, "//", "/*", "*/", "\"'", "", 
     "aleo as block const constant constructor dyn else export false final fn for if import in interface let mapping network "
     "none private program public record return self storage struct true view"sv, 
     "Final Fn Future address bool field group i128 i16 i32 i64 i8 identifier scalar signature string u128 u16 u32 u64 u8"sv, 0},
    {"LFE", "lfe", "lfe"sv, ";", "", "", "\"", "lisp", "", "", 0},
    {"LigoLANG", "ligolang", "ligo"sv, "//", "/*", "*/", "\"'", "", 
     "assert begin block case const contains else end failwith for from function if in is of remove skip step then to var while "
     "with"sv, "type"sv, 0},
    {"LilyPond", "lilypond", "ly ily"sv, "%", "%{", "%}", "\"", "", 
     "accepts addlyrics alias book bookpart chordmode chords consists context defaultchild denies description drummode drums "
     "etc figuremode figures header include inherit-acceptability language layout lyricmode lyricsto midi name new notemode "
     "paper remove score type version with"sv, 
     "Accidental AccidentalCautionary AccidentalPlacement AccidentalSuggestion Accidental_engraver Ambitus AmbitusAccidental "
     "AmbitusLine AmbitusNoteHead Ambitus_engraver Arpeggio Arpeggio_engraver Auto_beam_engraver Axis_group_engraver "
     "BalloonText Balloon_engraver BarLine BarNumber Bar_engraver Bar_number_engraver BassFigure BassFigureAlignment "
     "BassFigureBracket BassFigureContinuation BassFigureLine Beam Beam_collision_engraver Beam_engraver Beam_performer "
     "Beat_engraver Beat_performer BendAfter BendSpanner Bend_engraver Bend_spanner_engraver BreakAlignGroup BreakAlignment "
     "Break_align_engraver BreathingSign Breathing_sign_engraver C CaesuraScript Caesura_engraver CenteredBarNumber ChoirStaff "
     "ChordGrid ChordGridScore ChordName ChordNames ChordSquare Chord_name_engraver Chord_square_engraver "
     "Chord_tremolo_engraver Clef ClefModifier Clef_engraver ClusterSpanner ClusterSpannerBeacon Cluster_spanner_engraver "
     "CodaMark Collision_engraver CombineTextScript Completion_rest_engraver ControlPoint ControlPolygon "
     "Control_track_performer CueClef CueEndClef CueVoice Cue_clef_engraver Custos Custos_engraver Devnull Divisio "
     "Divisio_engraver DotColumn Dot_column_engraver Dots Dots_engraver DoublePercentRepeat DoubleRepeatSlash DrumStaff "
     "DrumVoice Drum_note_performer Drum_notes_engraver DurationLine Duration_line_engraver DynamicLineSpanner DynamicText "
     "DynamicTextSpanner Dynamic_align_engraver Dynamic_engraver Dynamic_performer Dynamics Episema Episema_engraver "
     "Extender_engraver F FiguredBass Figured_bass_engraver FingerGlideSpanner Finger_glide_engraver Fingering FingeringColumn "
     "Fingering_engraver Flag Font_size_engraver Footnote Footnote_engraver FretBoard FretBoards Fretboard_engraver G G2 GG "
     "Glissando Glissando_engraver Global GraceSpacing Grace_auto_beam_engraver Grace_beam_engraver Grace_engraver "
     "Grace_spacing_engraver GrandStaff GridChordName GridLine GridPoint Grid_chord_name_engraver Grid_line_span_engraver "
     "Grid_point_engraver Grob_pq_engraver Hairpin HorizontalBracket HorizontalBracketText Hyphen_engraver IIJ IJ "
     "InstrumentName InstrumentSwitch Instrument_name_engraver InternalGregorianStaff InternalMensuralStaff JumpScript "
     "Jump_engraver KeyCancellation KeySignature Key_engraver Key_performer KievanLigature KievanStaff KievanVoice "
     "Kievan_ligature_engraver LaissezVibrerTie LaissezVibrerTieColumn Laissez_vibrer_engraver LedgerLineSpanner "
     "Ledger_line_engraver LeftEdge LigatureBracket LyricExtender LyricHyphen LyricRepeatCount LyricSpace LyricText "
     "Lyric_engraver Lyric_performer Lyrics Mark_engraver Mark_performer Mark_tracking_translator MeasureCounter "
     "MeasureGrouping MeasureSpanner Measure_counter_engraver Measure_spanner_engraver MelodyItem Melody_engraver "
     "MensuralLigature MensuralStaff MensuralVoice Merge_rests_engraver MetronomeMark Metronome_mark_engraver MultiMeasureRest "
     "MultiMeasureRestNumber MultiMeasureRestScript MultiMeasureRestText New_fingering_engraver NonMusicalPaperColumn "
     "NoteCollision NoteColumn NoteHead NoteName NoteNames NoteSpacing Note_head_line_engraver Note_heads_engraver "
     "Note_name_engraver Note_performer Note_spacing_engraver NullVoice OneStaff OptionalMaterialBracket OttavaBracket "
     "Ottava_spanner_engraver Output_property_engraver Page_turn_engraver PaperColumn Paper_column_engraver Parentheses "
     "Parenthesis_engraver Part_combine_engraver PercentRepeat PercentRepeatCounter Percent_repeat_engraver PetrucciStaff "
     "PetrucciVoice PhrasingSlur Phrasing_slur_engraver PianoPedalBracket PianoStaff Piano_pedal_engraver Piano_pedal_performer "
     "Pitch_squash_engraver Pitched_trill_engraver RehearsalMark RepeatSlash RepeatTie RepeatTieColumn Repeat_tie_engraver Rest "
     "RestCollision Rest_collision_engraver Rest_engraver RhythmicStaff Rhythmic_column_engraver Score Script ScriptColumn "
     "ScriptRow Script_column_engraver Script_engraver Script_row_engraver SectionLabel SegnoMark SignumRepetitionis "
     "Slash_repeat_engraver Slur Slur_engraver Slur_performer SostenutoPedal SpacingSpanner Spacing_engraver SpanBar "
     "SpanBarStub Span_arpeggio_engraver Span_bar_engraver Span_bar_stub_engraver Span_stem_engraver Staff StaffEllipsis "
     "StaffGroup StaffGrouper StaffHighlight StaffSpacing StaffSymbol Staff_highlight_engraver Staff_performer "
     "Staff_symbol_engraver StandaloneRhythmScore StandaloneRhythmStaff StandaloneRhythmVoice StanzaNumber "
     "Stanza_number_engraver Stem StemStub StemTremolo Stem_engraver StringNumber StrokeFinger SustainPedal "
     "SustainPedalLineSpanner System SystemStartBar SystemStartBrace SystemStartBracket SystemStartSquare TabNoteHead TabStaff "
     "TabVoice Tab_note_heads_engraver Tab_tie_follow_engraver Tempo_performer TextMark TextScript TextSpanner Text_engraver "
     "Text_mark_engraver Text_spanner_engraver Tie TieColumn Tie_engraver Tie_performer TimeSignature Time_signature_engraver "
     "Time_signature_performer Timing Timing_translator TrillPitchAccidental TrillPitchGroup TrillPitchHead "
     "TrillPitchParentheses TrillSpanner Trill_spanner_engraver TupletBracket TupletNumber Tuplet_engraver Tweak_engraver "
     "UnaCordaPedal UnaCordaPedalLineSpanner VaticanaLigature VaticanaLyrics VaticanaScore VaticanaStaff VaticanaVoice "
     "VerticalAlignment VerticalAxisGroup Vertical_align_engraver Voice VoiceFollower VoltaBracket VoltaBracketSpanner "
     "Volta_engraver VowelTransition X-alignment-extent X-attachment X-common X-extent X-offset X-padding X-positions "
     "Y-attachment Y-common Y-extent Y-offset _! _- __ aDueText abs-fontsize abs-hspace abs-vspace absolute accent accentus "
     "acciaccatura accidental accidental-grob accidental-grobs accidental-padding accidentalGrouping accidentalStyle add-cauda "
     "add-join add-stem add-stem-support addChordShape addInstrumentDefinition addQuote additionalBassStrings "
     "additionalPitchPrefix adjacent-pure-heights adjacent-spanners aeolian after after-line-breaking afterGrace aikenHeads "
     "aikenHeadsMinor aikenThinHeads aikenThinHeadsMinor align-dir align-on-other alignAboveContext alignBelowContext "
     "all-elements allow-loose-spacing allow-span-bar allow-span-bar-above allowBreak allowPageTurn allowVoltaHook alterBroken "
     "alteration alteration-alist alterationGlyphs alternative alternativeNumber alternativeRestores alto altovarC ambitusAfter "
     "annotate-moving annotate-spacing annotation annotation-balloon annotation-line append-to-tag appendToTag "
     "appendToTagMarkup applyContext applyMusic applyOutput appoggiatura arabicStringNumbers arpeggio arpeggio-direction "
     "arpeggioArrowDown arpeggioArrowUp arpeggioBracket arpeggioNormal arpeggioParenthesis arranger arrow-head arrow-length "
     "arrow-width ascendens assertBeamQuant assertBeamSlope associatedVoice associatedVoiceContext associatedVoiceType atLeft "
     "atRight auctum augmentum auto-first-page-number auto-footnote auto-generated auto-knee-gap autoAccidentals autoBeamCheck "
     "autoBeamOff autoBeamOn autoBeaming autoBreaksOff autoBreaksOn autoCautionaries autoChange autoExtenders autoLineBreaksOff "
     "autoLineBreaksOn autoPageBreaksOff autoPageBreaksOn automatically-numbered average-spacing-wishes avoid-note-head "
     "avoid-scripts avoid-slur axes axis-group-parent-X axis-group-parent-Y bachschleifer backslashed-digit balloonGrobText "
     "balloonLengthOff balloonLengthOn balloonText bar bar-extent bar-line barCheckSynchronize barExtraVelocity barNumberCheck "
     "barNumberFormatter barNumberVisibility baritone baritonevarC baritonevarF bars-left bars-right base-shortest-duration "
     "baseline-skip basic-distance bass bassFigureExtendersOff bassFigureExtendersOn beam beam-segments beam-thickness "
     "beam-width beamExceptions beamHalfMeasure beamMaximumSubdivision beamMelismaBusy beamMinimumSubdivision "
     "beamed-stem-shorten beaming beamlet-default-length beatBase"sv, 0},
    {"Limbo", "limbo", "", "#", "", "", "\"'", "", 
     "alt break case con continue cyclic do else exitfor hd if implement import include iota len load nil orpick return spawn "
     "tagof tl to while"sv, "adt array big byte chan fn int list module of real ref self string type"sv, 0},
    {"Liquidsoap", "liquidsoap", "liq"sv, "#", "", "", "\"'", "", 
     "%else %endif %ifdef %ifencoder %ifndef %ifnencoder %ifnversion %ifversion %typeof and begin catch def do else elsif end "
     "false for fun if let not or re source then to true try while"sv, "bool float int unit"sv, 0},
    {"LiveCode Script", "livecode-script", "livecodescript"sv, "--", "", "", "\"'", "", 
     "BACKSLASH COLON COMMA CR CRLF DNSServers EIGHT EMPTY ENDOFFILE EOF FALSE FIVE FORMFEED FOUR ISOToMac LINEFEED NINE NONE "
     "NULL ONE PI QUOTE RETURN RIGHT SEVEN SIX SPACE TAB TEN THREE TRUE TWO URL ZERO abbr abbrev abbreviated abs acos add after "
     "aliasReference and annuity arrayDecode arrayEncode as ascending asin at base64Decode base64Encode baseConvert before "
     "binaryDecode binaryEncode binfile black breakpoint by cancel case catch charToNum character characters chars cipherNames "
     "codeunitOffset combine command commandNames compound compress constant constantNames convert cos dateItems decompress "
     "default descending detailed directories diskSpace dispatch div divide do each effective eighth element else end english "
     "extents fifth file files filter finally first flushEvents folders for forever format fourth from ftp function "
     "functionNames geometricMean get getprop global harmonicMean hasMemory hostAddress hostAddressToName http https if in "
     "include int1 int1s int2 int2s int4 int4s internet intersect into isNumber it item itemOffset items keys kill last "
     "libURLDownloadToFile libURLErrorData libURLFollowHttpRedirects libURLLastHTTPHeaders libURLLastRHHeaders "
     "libURLSetCustomHTTPHeaders libURLSetFTPListCommand libURLSetFTPMode libURLSetFTPStopTime libURLSetStatusCallback "
     "libURLVersion libURLftpCommand libURLresetAll libUrlFormData libUrlMultipartFormAddPart libUrlMultipartFormData "
     "libUrlSetAuthCallback libUrlSetExpect100 line lineOffset lines local localNames longFilePath lower macToISO matchChunk "
     "matchText matrixMultiply max md5Digest median merge mid middle millisec millisecond milliseconds millisecs min mod "
     "monthNames multiply nativeCharToNum ninth normal normalizeText numeric of offset on openProcessIDs openSockets or "
     "paragraph paragraphOffset paramCount peerAddress pendingMessages platform popStdDev popVariance populationVariance post "
     "prepare private processID real4 real8 rel relative rename repeat replace replaceText require resetAll resolve result "
     "revAddXMLNode revAppendXML revCloseCursor revCloseDatabase revCommitDatabase revCopyFile revCopyFolder revCopyXMLNode "
     "revCreateXMLTree revCreateXMLTreeFromFile revCurrentRecord revCurrentRecordIsFirst revCurrentRecordIsLast "
     "revDataFromQuery revDatabaseColumnCount revDatabaseColumnIsNull revDatabaseColumnLengths revDatabaseColumnNumbered "
     "revDatabaseColumnTypes revDatabaseConnectResult revDatabaseCursors revDatabaseID revDatabaseTableNames revDatabaseType "
     "revDeleteAllXMLTrees revDeleteFolder revDeleteXMLNode revDeleteXMLTree revExecuteSQL revGetDatabaseDriverPath revGoURL "
     "revInsertXMLNode revMoveFolder revMoveToFirstRecord revMoveToLastRecord revMoveToNextRecord revMoveToPreviousRecord "
     "revMoveToRecord revMoveXMLNode revNumberOfRecords revPutIntoXMLNode revRollBackDatabase revSetDatabaseDriverPath "
     "revSetXMLAttribute revUnixFromMacPath revXMLAddDTD revXMLAttributeValues revXMLChildContents revXMLChildNames "
     "revXMLDataFromXPathQuery revXMLEvaluateXPath revXMLFirstChild revXMLMatchingNode revXMLNextSibling revXMLNodeContents "
     "revXMLNumberOfChildren revXMLParent revXMLPreviousSibling revXMLRPC_AddParam revXMLRPC_CreateRequest "
     "revXMLRPC_DeleteDocument revXMLRPC_DeleteParam revXMLRPC_Documents revXMLRPC_Error revXMLRPC_Execute revXMLRPC_Free "
     "revXMLRPC_FreeAll revXMLRPC_GetHost revXMLRPC_GetMethod revXMLRPC_GetParam revXMLRPC_GetParamCount revXMLRPC_GetParamNode "
     "revXMLRPC_GetParamType revXMLRPC_GetPath revXMLRPC_GetPort revXMLRPC_GetProtocol revXMLRPC_GetRequest "
     "revXMLRPC_GetResponse revXMLRPC_GetSocket revXMLRPC_SetHost revXMLRPC_SetMethod revXMLRPC_SetPort revXMLRPC_SetProtocol "
     "revXMLRPC_SetSocket revXMLRootNode revXMLText revXMLValidateDTD revZipAddItemWithData revZipAddItemWithFile revZipCancel "
     "revZipCloseArchive revZipDeleteItem revZipDescribeItem revZipEnumerateItems revZipExtractItemToFile revZipOpenArchive "
     "revZipOpenArchives revZipRenameItem revZipReplaceItemWithData revZipReplaceItemWithFile revZipSetProgressCallback "
     "revdb_closeCursor revdb_columnbynumber revdb_columncount revdb_columnisnull revdb_columnlengths revdb_columnnames "
     "revdb_columntypes revdb_commit revdb_connectionerr revdb_currentrecord revdb_cursorconnection revdb_cursorerr "
     "revdb_cursors revdb_dbtype revdb_disconnect revdb_execute revdb_movefirst revdb_movelast revdb_movenext revdb_moveprev "
     "revdb_query revdb_querylist revdb_recordcount revdb_rollback revdb_tablenames round sampVariance sec second seconds secs "
     "send sentenceOffset setprop seventh sha1Digest shell shortFilePath sin sixth sort specialFolderPath split sqrt "
     "standardDeviation statRound stdDev stderr stdin stdout subtract sum switch sysError system systemVersion tan tempName "
     "tenth textDecode textEncode the then third throw tick ticks to token tokenOffset transpose truewordOffset trunc try uInt1 "
     "uInt1s uInt2 uInt2s uInt4 uInt4s uniDecode uniEncode union until upper urlDecode urlEncode urlStatus using value "
     "variableNames variance version wait waitDepth weekdayNames while whole with without word wordOffset words wrap write "
     "xsltApplyStylesheet xsltLoadStylesheet xsltLoadStylesheetFromFile"sv, "any char dateTime integer long set short string text time uuid"sv, 0},
    {"LiveScript", "livescript", "ls _ls /Slakefile"sv, "#", "/*", "*/", "\"'", "", 
     "Infinity NaN break by catch class const continue delete else extends false finally for if in instanceof loop new no null "
     "of off on own return super switch then this throw til to true try typeof undefined unless until var void when while yes"sv, 
     "Array BigInt Boolean Date Error Function Math Number Object RegExp String Symbol decodeURI decodeURIComponent document "
     "encodeURI encodeURIComponent eval globalThis isFinite isNaN parseFloat parseInt window"sv, 0},
    {"Lobster", "lobster", "lobster"sv, "//", "/*", "*/", "\"'", "", 
     "abstract and attribute break case catch class collectwhile color_black color_blue color_blue_violet color_chartreuse "
     "color_cyan color_dark_blue color_dark_green color_dark_grey color_dark_red color_darkest_grey color_dodgerblue "
     "color_green color_grey color_light_blue color_light_green color_light_grey color_light_red color_lightest_grey "
     "color_olive color_orange color_pink color_pink_violet color_purple color_red color_springgreen color_teal color_white "
     "color_yellow connect constructor def default elif else enum enum_flags exists false filter filterindices find fold for "
     "forbias forever forrange forrangeincl forscale forxy from guard if import insertion_sort is let mapxy member member_frame "
     "namespace nest_if nil not or pakfile private program protect qsort qsort_in_place reduce reducerev resource return "
     "return_after reverse split static static_frame struct switch throw true try typeof var while xy_0 xy_0i xy_1 xy_1i xy_h "
     "xy_w xy_wi xy_x xy_xi xy_xy xy_y xy_yi xy_z xy_zi"sv, "any bool color float int map string void xy xy_f xy_i xyz xyz_f xyz_i xyzw xyzw_f xyzw_i"sv, 0},
    {"Logtalk", "logtalk", "lgt logtalk"sv, "%", "", "", "\"", "", 
     "abolish abolish_category abolish_events abolish_object abolish_protocol abs acos acyclic_term after alias arg asin "
     "asserta assertz at_end_of_stream atan atan2 atom atom_chars atom_codes atom_concat atom_length atomic bagof before "
     "built_in call callable calls catch category category_property ceiling char_code char_conversion clause close coinductive "
     "compare complements complements_object compound conforms_to_protocol context copy_term cos create_category "
     "create_logtalk_flag create_object create_protocol current_category current_char_conversion current_event current_input "
     "current_logtalk_flag current_object current_op current_output current_predicate current_prolog_flag current_protocol "
     "define_events discontiguous div domain_error dynamic elif else encoding end_category end_object end_protocol endif "
     "ensure_loaded evaluation_error existence_error exp expand_goal expand_term export extends extends_category extends_object "
     "extends_protocol fail false findall float float_fractional_part float_integer_part floor flush_output forall forward "
     "functor get_byte get_char get_code goal_expansion ground halt if ignore implements implements_protocol imports "
     "imports_category include info initialization instantiates instantiates_class instantiation_error integer is keysort log "
     "logtalk_compile logtalk_library_path logtalk_load logtalk_load_context logtalk_make max meta_non_terminal meta_predicate "
     "min mod mode module multifile nl nonvar number number_chars number_codes numbervars object object_property once op open "
     "parameter peek_byte peek_char peek_code permission_error phrase predicate_property private protected protocol "
     "protocol_property public put_byte put_char put_code read read_term reexport rem repeat representation_error "
     "resource_error retract retractall round self sender set_input set_logtalk_flag set_output set_prolog_flag "
     "set_stream_position setof sign sin sort specializes specializes_class sqrt stream_property sub_atom subsumes_term "
     "synchronized syntax_error system_error tan term_expansion term_variables this threaded threaded_call threaded_cancel "
     "threaded_engine threaded_engine_create threaded_engine_destroy threaded_engine_fetch threaded_engine_next "
     "threaded_engine_post threaded_engine_self threaded_engine_yield threaded_exit threaded_ignore threaded_notify "
     "threaded_once threaded_peek threaded_wait throw true truncate type_error unify_with_occurs_check uninstantiation_error "
     "use_module uses var write write_canonical write_term writeq xor"sv, "", 0},
    {"LOLCODE", "lolcode", "lol"sv, "BTW", "", "", "\"'", "", 
     "ALL AN BIGGR BUKKIT CAN DIFFRINT EITHER FAIL FOUND GTFO HAI HOW IS ITZ IZ KTHX KTHXBYE MAEK MEBBE MKAY NOOB NOT NUMBAR "
     "NUMBR OF OIC OMG OMGWTF PLZ SMALLR TIL TROOF WILE WIN WON WTF? YARN YR"sv, "ANY"sv, 10},
    {"lsFusion", "lsfusion", "lsf"sv, "//", "/*", "*/", "\"'", "", 
     "ABSTRACT ACTION ACTIONS ACTIVATE ACTIVE AFTER AGGR ALL AND APPEND APPLY AS ASK ASON ASYNCUPDATE ATTACH ATTR AUTO "
     "AUTOREFRESH AUTOSET AUTOSIZE BACKGROUND BCC BEFORE BODY BODYPARAMHEADERS BODYPARAMNAMES BODYURL BOTTOM BOX BPISTRING "
     "BPSTRING BREAK BY CALENDAR CANCEL CANONICALNAME CASE CATCH CC CENTER CHANGE CHANGEABLE CHANGECLASS CHANGED CHANGEKEY "
     "CHANGEMOUSE CHANGEWYS CHARSET CHARWIDTH CHECK CHECKED CLASS CLASSCHOOSER CLASSES CLIENT CLOSE COLLAPSE COLOR COLUMN "
     "COLUMNS COMPLEX CONCAT CONFIG CONFIRM CONNECTION CONSTRAINT CONSTRAINTFILTER CONTAINER CONTAINERH CONTAINERV CONTEXTMENU "
     "CONTINUE COOKIES COOKIESTO CSV CSVFILE CSVLINK CUSTOM CUSTOMS CYCLES DATA DB DBF DBFFILE DBFLINK DEFAULT DEFAULTCOMPARE "
     "DELAY DELETE DESC DESIGN DIALOG DISABLE DISABLEIF DO DOC DOCKED DOCX DOWN DRAW DRAWROOT DRILLDOWN DROP DROPCHANGED "
     "DROPPED ECHO EDIT ELSE EMAIL EMBEDDED END EQUAL ERROR ESCAPE EVAL EVENTID EVENTS EXCELFILE EXCELLINK EXCEPTLAST EXCLUSIVE "
     "EXEC EXPAND EXPORT EXTEND EXTERNAL EXTID EXTKEY EXTNULL FALSE FIELDS FILE FILTER FILTERBOX FILTERCONTROLS FILTERGROUP "
     "FILTERGROUPS FILTERS FINALLY FIRST FIXED FLEX FOCUSED FOLDER FOOTER FOR FOREGROUND FORM FORMEXTID FORMS FORMULA FROM FULL "
     "GET GLOBAL GOAFTER GRID GRIDBOX GROUP GROUPCHANGE HALIGN HEADER HEADERS HEADERSTO HIDE HIDESCROLLBARS HIDETITLE HINT "
     "HINTNOUPDATE HINTTABLE HORIZONTAL HOVER HTML HTMLFILE HTMLLINK HTMLTEXT HTTP IF IMAGE IMAGEFILE IMAGELINK IMPORT "
     "IMPOSSIBLE IN INDEX INDEXED INFO INIT INLINE INPUT INTERNAL INTERVAL IS ISCLASS ISTRING JAVA JOIN JSONFILE JSONLINK "
     "JSONTEXT KEY KEYPRESS LAST LAZY LEFT LIKE LIMIT LINK LOCAL LOCALASYNC LOG LOGGABLE LSF MANAGESESSION MATCH MATERIALIZED "
     "MAX MEASURE MEASURES MEMO MENU MESSAGE META MIN MODULE MOUSE MOVE MS MULTI NAGGR NAME NAMEDFILE NAMESPACE NATIVE "
     "NAVIGATOR NESTED NESTEDSESSION NEW NEWCONNECTION NEWEDIT NEWEXECUTOR NEWSESSION NEWSQL NEWTHREAD NO NOCANCEL NOCHANGE "
     "NOCLASSES NOCLOSE NOCOMPLEX NOCONSTRAINTFILTER NOCUSTOM NODEFAULT NOENCODE NOESCAPE NOEXTID NOFLEX NOHEADER NOHINT "
     "NOIMAGE NOINLINE NOMANAGESESSION NONULL NOPREVIEW NOREPLACE NOSELECT NOSETTINGS NOSTICKY NOT NOTABBED NOWAIT NULL NUMERIC "
     "OBJECTS OFFSET OK ON OPTIMISTICASYNC OPTIONS OR ORDER ORDERS OVERRIDE PAGESIZE PANEL PARAMS PARENT PARTITION PASSWORD "
     "PATCH PATTERN PDF PDFFILE PDFLINK PERIOD PG PIVOT POPUP POSITION POST PREREAD PREV PREVIEW PRINT PRIORITY PROPERTIES "
     "PROPERTY PROPERTYDRAW PROPORTION PUT QUERYCLOSE QUERYOK QUICKFILTER RAWFILE RAWLINK READ READONLY READONLYIF RECALCULATE "
     "RECURSION REFLECTION REGEXP REMOVE REPLACE REPORT REPORTFILES REPORTS REQUEST REQUIRE RESOLVE RETURN RGB RICHTEXT RIGHT "
     "ROOT ROUND ROW ROWS RTF SCHEDULE SCREENSHOT SCROLL SEEK SELECT SELECTED SELECTOR SERIALIZABLE SERVER SETCHANGED "
     "SETDROPPED SETTINGS SHEET SHOW SHOWDEP SHOWIF SHOWREC SHOWTYPE SINGLE SPLITH SPLITV SQL START STEP STICKY STRETCH STRICT "
     "STRONG STRUCT SUBJECT SUBREPORT SUCCESS SUM TAB TABBED TABLE TABLEFILE TABLELINK TAG TBOOLEAN TCP TEXTFILE TEXTHALIGN "
     "TEXTLINK TEXTVALIGN TFALSE THEN THISSESSION THREADS TO TOOLBAR TOOLBARBOX TOOLBARLEFT TOOLBARRIGHT TOOLBARSYSTEM TOP TREE "
     "TRUE TRY TSQUERY TSVECTOR TTRUE UDP UNGROUP UP USER USERFILTER USERFILTERS VALIGN VALUE VERTICAL VIDEOFILE VIDEOLINK VIEW "
     "VIEWTYPE WAIT WARN WEAK WHEN WHERE WHILE WINDOW WITHIN WORDFILE WORDLINK WRITE XLS XLSX XML XMLFILE XMLLINK XOR YEAR YES "
     "YESNO ZDATETIME"sv, "BOOLEAN DATE DATETIME DOUBLE FLOAT INTEGER JSON LIST LONG MAP OBJECT SET STRING TEXT TIME"sv, 0},
    {"LSL", "lsl", "lsl lslp"sv, "//", "/*", "*/", "\"'", "", 
     "ACTIVE AGENT AGENT_ALWAYS_RUN AGENT_ATTACHMENTS AGENT_AUTOPILOT AGENT_AWAY AGENT_BUSY AGENT_BY_LEGACY_NAME "
     "AGENT_BY_USERNAME AGENT_CROUCHING AGENT_FLYING AGENT_IN_AIR AGENT_LIST_PARCEL AGENT_LIST_PARCEL_OWNER AGENT_LIST_REGION "
     "AGENT_MOUSELOOK AGENT_ON_OBJECT AGENT_SCRIPTED AGENT_SITTING AGENT_TYPING AGENT_WALKING ALL_SIDES ANIM_ON "
     "ATTACH_AVATAR_CENTER ATTACH_BACK ATTACH_BELLY ATTACH_CHEST ATTACH_CHIN ATTACH_HEAD ATTACH_HUD_BOTTOM "
     "ATTACH_HUD_BOTTOM_LEFT ATTACH_HUD_BOTTOM_RIGHT ATTACH_HUD_CENTER_1 ATTACH_HUD_CENTER_2 ATTACH_HUD_TOP_CENTER "
     "ATTACH_HUD_TOP_LEFT ATTACH_HUD_TOP_RIGHT ATTACH_LEAR ATTACH_LEFT_PEC ATTACH_LEYE ATTACH_LFOOT ATTACH_LHAND ATTACH_LHIP "
     "ATTACH_LLARM ATTACH_LLLEG ATTACH_LSHOULDER ATTACH_LUARM ATTACH_LULEG ATTACH_MOUTH ATTACH_NECK ATTACH_NOSE ATTACH_PELVIS "
     "ATTACH_REAR ATTACH_REYE ATTACH_RFOOT ATTACH_RHAND ATTACH_RHIP ATTACH_RIGHT_PEC ATTACH_RLARM ATTACH_RLLEG ATTACH_RSHOULDER "
     "ATTACH_RUARM ATTACH_RULEG AVOID_CHARACTERS AVOID_DYNAMIC_OBSTACLES AVOID_NONE CAMERA_ACTIVE CAMERA_BEHINDNESS_ANGLE "
     "CAMERA_BEHINDNESS_LAG CAMERA_DISTANCE CAMERA_FOCUS CAMERA_FOCUS_LAG CAMERA_FOCUS_LOCKED CAMERA_FOCUS_OFFSET "
     "CAMERA_FOCUS_THRESHOLD CAMERA_PITCH CAMERA_POSITION CAMERA_POSITION_LAG CAMERA_POSITION_LOCKED CHANGED_ALLOWED_DROP "
     "CHANGED_COLOR CHANGED_INVENTORY CHANGED_LINK CHANGED_MEDIA CHANGED_OWNER CHANGED_REGION CHANGED_REGION_START "
     "CHANGED_SCALE CHANGED_SHAPE CHANGED_TELEPORT CHANGED_TEXTURE CHARACTER_AVOIDANCE_MODE CHARACTER_CMD_JUMP "
     "CHARACTER_CMD_STOP CHARACTER_DESIRED_SPEED CHARACTER_LENGTH CHARACTER_MAX_ACCEL CHARACTER_MAX_DECEL CHARACTER_MAX_SPEED "
     "CHARACTER_ORIENTATION CHARACTER_RADIUS CHARACTER_TYPE CHARACTER_TYPE_A CHARACTER_TYPE_B CHARACTER_TYPE_C CHARACTER_TYPE_D "
     "CHARACTER_TYPE_NONE CLICK_ACTION_BUY CLICK_ACTION_NONE CLICK_ACTION_OPEN CLICK_ACTION_OPEN_MEDIA CLICK_ACTION_PAY "
     "CLICK_ACTION_PLAY CLICK_ACTION_SIT CLICK_ACTION_TOUCH CLICK_ACTION_ZOOM CONTENT_TYPE_ATOM CONTENT_TYPE_FORM "
     "CONTENT_TYPE_HTML CONTENT_TYPE_JSON CONTENT_TYPE_LLSD CONTENT_TYPE_RSS CONTENT_TYPE_TEXT CONTENT_TYPE_XHTML "
     "CONTENT_TYPE_XML CONTROL_BACK CONTROL_DOWN CONTROL_FWD CONTROL_LBUTTON CONTROL_LEFT CONTROL_ML_LBUTTON CONTROL_RIGHT "
     "CONTROL_ROT_LEFT CONTROL_ROT_RIGHT CONTROL_UP DATA_BORN DATA_NAME DATA_ONLINE DATA_PAYINFO DATA_SIM_POS DATA_SIM_RATING "
     "DATA_SIM_STATUS DEBUG_CHANNEL DEG_TO_RAD DENSITY EOF ERR_GENERIC ERR_MALFORMED_PARAMS ERR_PARCEL_PERMISSIONS "
     "ERR_RUNTIME_PERMISSIONS ERR_THROTTLED FALSE FORCE_DIRECT_PATH FRICTION GCNP_RADIUS GCNP_STATIC GRAVITY_MULTIPLIER "
     "HORIZONTAL HTTP_BODY_MAXLENGTH HTTP_BODY_TRUNCATED HTTP_CUSTOM_HEADER HTTP_METHOD HTTP_MIMETYPE HTTP_PRAGMA_NO_CACHE "
     "HTTP_VERBOSE_THROTTLE HTTP_VERIFY_CERT INVENTORY_ALL INVENTORY_ANIMATION INVENTORY_BODYPART INVENTORY_CLOTHING "
     "INVENTORY_GESTURE INVENTORY_LANDMARK INVENTORY_NONE INVENTORY_NOTECARD INVENTORY_OBJECT INVENTORY_SCRIPT INVENTORY_SOUND "
     "INVENTORY_TEXTURE JSON_APPEND JSON_ARRAY JSON_DELETE JSON_FALSE JSON_INVALID JSON_NULL JSON_NUMBER JSON_OBJECT "
     "JSON_STRING JSON_TRUE KFM_CMD_PAUSE KFM_CMD_PLAY KFM_CMD_SET_MODE KFM_CMD_STOP KFM_COMMAND KFM_DATA KFM_FORWARD KFM_LOOP "
     "KFM_MODE KFM_PING_PONG KFM_REVERSE KFM_ROTATION KFM_TRANSLATION LAND_LEVEL LAND_LOWER LAND_NOISE LAND_RAISE LAND_REVERT "
     "LAND_SMOOTH LINK_ALL_CHILDREN LINK_ALL_OTHERS LINK_ROOT LINK_SET LINK_THIS LIST_STAT_GEOMETRIC_MEAN LIST_STAT_MAX "
     "LIST_STAT_MEAN LIST_STAT_MEDIAN LIST_STAT_MIN LIST_STAT_NUM_COUNT LIST_STAT_RANGE LIST_STAT_STD_DEV LIST_STAT_SUM "
     "LIST_STAT_SUM_SQUARES LOOP MASK_BASE MASK_EVERYONE MASK_GROUP MASK_NEXT MASK_OWNER NULL_KEY OBJECT_ATTACHED_POINT "
     "OBJECT_CHARACTER_TIME OBJECT_CREATOR OBJECT_DESC OBJECT_GROUP OBJECT_NAME OBJECT_OWNER OBJECT_PATHFINDING_TYPE "
     "OBJECT_PHANTOM OBJECT_PHYSICS OBJECT_PHYSICS_COST OBJECT_POS OBJECT_PRIM_EQUIVALENCE OBJECT_RENDER_WEIGHT "
     "OBJECT_RETURN_PARCEL OBJECT_RETURN_REGION OBJECT_ROOT OBJECT_ROT OBJECT_SCRIPT_MEMORY OBJECT_SCRIPT_TIME "
     "OBJECT_SERVER_COST OBJECT_STREAMING_COST OBJECT_TEMP_ON_REZ OBJECT_UNKNOWN_DETAIL OBJECT_VELOCITY OPT_AVATAR "
     "OPT_CHARACTER OPT_EXCLUSION_VOLUME OPT_LEGACY_LINKSET OPT_MATERIAL_VOLUME OPT_OTHER OPT_STATIC_OBSTACLE OPT_WALKABLE "
     "PARCEL_COUNT_GROUP PARCEL_COUNT_OTHER PARCEL_COUNT_OWNER PARCEL_COUNT_SELECTED PARCEL_COUNT_TEMP PARCEL_COUNT_TOTAL "
     "PARCEL_DETAILS_AREA PARCEL_DETAILS_DESC PARCEL_DETAILS_GROUP PARCEL_DETAILS_ID PARCEL_DETAILS_NAME PARCEL_DETAILS_OWNER "
     "PARCEL_FLAG_ALLOW_DAMAGE PARCEL_FLAG_ALLOW_FLY PARCEL_FLAG_USE_BAN_LIST PARCEL_MEDIA_COMMAND_URL PASSIVE "
     "PAYMENT_INFO_ON_FILE PAYMENT_INFO_USED PAY_DEFAULT PAY_HIDE PERMISSION_ATTACH PERMISSION_CHANGE_LINKS PERMISSION_DEBIT "
     "PERMISSION_TAKE_CONTROLS PERMISSION_TELEPORT PERMISSION_TRACK_CAMERA PERM_ALL PERM_COPY PERM_MODIFY PERM_MOVE "
     "PERM_TRANSFER PI PING_PONG PI_BY_TWO PRIM_BUMP_BARK PRIM_BUMP_BLOBS PRIM_BUMP_BRICKS PRIM_BUMP_BRIGHT PRIM_BUMP_CHECKER "
     "PRIM_BUMP_CONCRETE PRIM_BUMP_DARK PRIM_BUMP_DISKS PRIM_BUMP_GRAVEL PRIM_BUMP_LARGETILE PRIM_BUMP_NONE PRIM_BUMP_SHINY "
     "PRIM_BUMP_SIDING PRIM_BUMP_STONE PRIM_BUMP_STUCCO PRIM_BUMP_SUCTION PRIM_BUMP_TILE PRIM_BUMP_WEAVE PRIM_BUMP_WOOD "
     "PRIM_COLOR PRIM_DESC PRIM_FLEXIBLE PRIM_FULLBRIGHT PRIM_GLOW PRIM_HOLE_CIRCLE PRIM_HOLE_DEFAULT PRIM_HOLE_SQUARE "
     "PRIM_HOLE_TRIANGLE PRIM_LINK_TARGET PRIM_MATERIAL PRIM_MATERIAL_FLESH PRIM_MATERIAL_GLASS PRIM_MATERIAL_METAL "
     "PRIM_MATERIAL_PLASTIC PRIM_MATERIAL_RUBBER PRIM_MATERIAL_STONE PRIM_MATERIAL_WOOD PRIM_MEDIA_AUTO_LOOP "
     "PRIM_MEDIA_AUTO_PLAY PRIM_MEDIA_AUTO_SCALE PRIM_MEDIA_AUTO_ZOOM PRIM_MEDIA_CONTROLS PRIM_MEDIA_CONTROLS_MINI "
     "PRIM_MEDIA_CURRENT_URL PRIM_MEDIA_HEIGHT_PIXELS PRIM_MEDIA_HOME_URL PRIM_MEDIA_PARAM_MAX PRIM_MEDIA_PERMS_CONTROL "
     "PRIM_MEDIA_PERM_ANYONE PRIM_MEDIA_PERM_GROUP PRIM_MEDIA_PERM_NONE PRIM_MEDIA_PERM_OWNER PRIM_MEDIA_WHITELIST "
     "PRIM_MEDIA_WIDTH_PIXELS PRIM_NAME PRIM_OMEGA PRIM_PHANTOM PRIM_PHYSICS PRIM_PHYSICS_SHAPE_NONE PRIM_PHYSICS_SHAPE_PRIM "
     "PRIM_PHYSICS_SHAPE_TYPE PRIM_POINT_LIGHT PRIM_POSITION PRIM_POS_LOCAL PRIM_ROTATION PRIM_ROT_LOCAL "
     "PRIM_SCULPT_FLAG_INVERT PRIM_SCULPT_FLAG_MIRROR PRIM_SCULPT_TYPE_MASK PRIM_SCULPT_TYPE_PLANE PRIM_SCULPT_TYPE_SPHERE "
     "PRIM_SCULPT_TYPE_TORUS PRIM_SHINY_HIGH PRIM_SHINY_LOW PRIM_SHINY_MEDIUM PRIM_SHINY_NONE PRIM_SIZE PRIM_SLICE "
     "PRIM_TEMP_ON_REZ PRIM_TEXGEN PRIM_TEXGEN_DEFAULT PRIM_TEXGEN_PLANAR PRIM_TEXT PRIM_TEXTURE PRIM_TYPE PRIM_TYPE_BOX "
     "PRIM_TYPE_CYLINDER PRIM_TYPE_PRISM PRIM_TYPE_RING PRIM_TYPE_SCULPT PRIM_TYPE_SPHERE PRIM_TYPE_TORUS PRIM_TYPE_TUBE "
     "PROFILE_NONE PROFILE_SCRIPT_MEMORY PSYS_PART_BF_DEST_COLOR PSYS_PART_BF_ONE PSYS_PART_BF_ZERO PSYS_PART_BOUNCE_MASK "
     "PSYS_PART_EMISSIVE_MASK PSYS_PART_END_ALPHA PSYS_PART_END_COLOR PSYS_PART_END_GLOW PSYS_PART_END_SCALE PSYS_PART_FLAGS "
     "PSYS_PART_MAX_AGE PSYS_PART_RIBBON_MASK PSYS_PART_START_ALPHA PSYS_PART_START_COLOR PSYS_PART_START_GLOW "
     "PSYS_PART_START_SCALE PSYS_PART_WIND_MASK PSYS_SRC_ACCEL PSYS_SRC_ANGLE_BEGIN PSYS_SRC_ANGLE_END PSYS_SRC_BURST_RADIUS "
     "PSYS_SRC_BURST_RATE PSYS_SRC_BURST_SPEED_MAX PSYS_SRC_BURST_SPEED_MIN PSYS_SRC_MAX_AGE PSYS_SRC_OMEGA PSYS_SRC_PATTERN "
     "PSYS_SRC_PATTERN_ANGLE PSYS_SRC_PATTERN_DROP PSYS_SRC_PATTERN_EXPLODE PSYS_SRC_TARGET_KEY PSYS_SRC_TEXTURE PUBLIC_CHANNEL "
     "PURSUIT_FUZZ_FACTOR PURSUIT_GOAL_TOLERANCE PURSUIT_INTERCEPT PURSUIT_OFFSET PU_EVADE_HIDDEN PU_EVADE_SPOTTED "
     "PU_FAILURE_INVALID_GOAL PU_FAILURE_INVALID_START PU_FAILURE_NO_NAVMESH PU_FAILURE_OTHER PU_FAILURE_TARGET_GONE "
     "PU_FAILURE_UNREACHABLE PU_GOAL_REACHED RAD_TO_DEG RCERR_CAST_TIME_EXCEEDED RCERR_SIM_PERF_LOW RCERR_UNKNOWN RC_DATA_FLAGS "
     "RC_DETECT_PHANTOM RC_GET_LINK_NUM RC_GET_NORMAL RC_GET_ROOT_KEY RC_MAX_HITS RC_REJECT_AGENTS RC_REJECT_LAND "
     "RC_REJECT_NONPHYSICAL RC_REJECT_PHYSICAL RC_REJECT_TYPES REGION_FLAG_ALLOW_DAMAGE REGION_FLAG_BLOCK_FLY "
     "REGION_FLAG_FIXED_SUN REGION_FLAG_SANDBOX REMOTE_DATA_CHANNEL REMOTE_DATA_REPLY REMOTE_DATA_REQUEST REQUIRE_LINE_OF_SIGHT "
     "RESTITUTION REVERSE ROTATE SCALE SCRIPTED SMOOTH SQRT2 STATUS_BLOCK_GRAB STATUS_BLOCK_GRAB_OBJECT STATUS_BOUNDS_ERROR "
     "STATUS_CAST_SHADOWS STATUS_DIE_AT_EDGE STATUS_INTERNAL_ERROR STATUS_MALFORMED_PARAMS STATUS_NOT_FOUND "
     "STATUS_NOT_SUPPORTED STATUS_OK STATUS_PHANTOM STATUS_PHYSICS STATUS_RETURN_AT_EDGE STATUS_ROTATE_X STATUS_ROTATE_Y "
     "STATUS_ROTATE_Z STATUS_SANDBOX STATUS_TYPE_MISMATCH STATUS_WHITELIST_FAILED STRING_TRIM STRING_TRIM_HEAD STRING_TRIM_TAIL "
     "TEXTURE_BLANK TEXTURE_DEFAULT TEXTURE_MEDIA TEXTURE_PLYWOOD TEXTURE_TRANSPARENT TOUCH_INVALID_FACE TOUCH_INVALID_TEXCOORD "
     "TOUCH_INVALID_VECTOR TRAVERSAL_TYPE TRAVERSAL_TYPE_FAST TRAVERSAL_TYPE_NONE TRAVERSAL_TYPE_SLOW TRUE TWO_PI TYPE_FLOAT "
     "TYPE_INTEGER TYPE_INVALID TYPE_KEY TYPE_ROTATION TYPE_STRING TYPE_VECTOR URL_REQUEST_DENIED URL_REQUEST_GRANTED "
     "VEHICLE_BANKING_MIX VEHICLE_BUOYANCY VEHICLE_HOVER_EFFICIENCY VEHICLE_HOVER_HEIGHT VEHICLE_HOVER_TIMESCALE "
     "VEHICLE_REFERENCE_FRAME VEHICLE_TYPE_AIRPLANE VEHICLE_TYPE_BALLOON VEHICLE_TYPE_BOAT VEHICLE_TYPE_CAR VEHICLE_TYPE_NONE "
     "VEHICLE_TYPE_SLED VERTICAL ZERO_ROTATION ZERO_VECTOR do else for if jump llGodLikeRezObject llSetInventoryPermMask "
     "llSetObjectPermMask print return while"sv, 
     "at_rot_target at_target attach changed collision collision_end collision_start control dataserver email float "
     "http_request http_response integer key land_collision land_collision_end land_collision_start link_message list listen "
     "money moving_end moving_start no_sensor not_at_rot_target not_at_target object_rez on_rez path_update quaternion "
     "remote_data rotation run_time_permissions sensor state_entry state_exit string timer touch touch_end touch_start "
     "transaction_result vector"sv, 0},
    {"M", "m", "mumps"sv, ";", "", "", "\"", "", 
     "break close do else for goto halt hang if job kill lock merge new open quit read set tcommit trollback tstart use view "
     "write xecute"sv, "", 0},
    {"M3U", "m3u", "m3u m3u8"sv, "#", "", "", "\"'", "", "EXT-X EXT-X- EXT-X-BYTERANGE EXTBYT EXTINF EXTM3U EXTM3U8 EXTVLCOPT PLAYLIST"sv, "", 8},
    {"Macaulay2", "macaulay2", "m2"sv, "--", "", "", "\"'", "", 
     "SPACE TEST and break breakpoint catch continue do elapsedTime elapsedTiming else except finish for from global if in list "
     "local new not of or profile return shield step symbol then threadLocal threadVariable throw time timing to trap try when "
     "while xor"sv, 
     "ANCHOR Adjacent AffineVariety Analyzer AngleBarList Array AssociativeExpression AtomicInt BLOCKQUOTE BODY BOLD BR BUTTON "
     "Bag BasicList BettiTally BinaryOperation Boolean CC CCi CDATA CODE COMMENT CacheTable CoherentSheaf Command "
     "CompiledFunction CompiledFunctionBody CompiledFunctionClosure Complex ComplexField ComplexMap Constant DD DIV DL DT "
     "Database Descent Describe Dictionary DirectSum Divide DocumentTag EM Eliminate EngineRing Equation Error ExampleItem "
     "Expression File FilePosition FractionField Function FunctionApplication FunctionBody FunctionClosure GaloisField "
     "GeneralOrderedMonoid GlobalDictionary GradedModule GradedModuleMap GroebnerBasis GroebnerBasisOptions HEAD HEADER1 "
     "HEADER2 HEADER3 HEADER4 HEADER5 HEADER6 HR HREF HTML HashTable HeaderType Holder Hybrid Hypertext HypertextContainer "
     "HypertextParagraph HypertextVoid IFRAME IMG INDENT INPUT ITALIC Ideal ImmutableType IndeterminateNumber IndexedVariable "
     "IndexedVariableTable InexactField InexactFieldFamily InexactNumber InfiniteNumber IntermediateMarkUpType Iterator KBD "
     "Keyword LABEL LATER LI LINK LITERAL List LocalDictionary LowerBound MENU META Manipulator MapExpression MarkUpType Matrix "
     "MatrixExpression MethodFunction MethodFunctionBinary MethodFunctionSingle Minus Module Monoid MonoidElement MonomialIdeal "
     "MultigradedBettiTally MutableHashTable MutableList MutableMatrix Mutex Net NetFile Nothing Number NumberedVerticalList OL "
     "OneExpression Option OptionTable OrderedMonoid PARA PRE Package Parenthesize Parser Partition PolynomialRing Power "
     "Product ProductOrder Program ProgramRun ProjectiveVariety Pseudocode PseudocodeClosure QQ QuotientRing RR RRi RealField "
     "Resolution Ring RingElement RingFamily RingMap RowExpression SAMP SCRIPT SMALL SPAN STRONG STYLE SUB SUBSECTION SUP "
     "ScriptedFunctor SelfInitializingType Sequence Set SheafExpression SheafMap SheafOfRings SparseVectorExpression String "
     "Subscript Sum SumOfTwists Superscript Symbol SymbolBody TABLE TD TEX TH TITLE TO TO2 TOH TR TT Table Tally Task "
     "TensorProduct TestInput Thing Time Type UL URL VAR Variety Vector VectorExpression VerticalList VirtualTally VisibleList "
     "WrapperType ZZ ZeroExpression"sv, 0},
    {"Mako", "mako", "mako mao"sv, "##", "", "", "\"'", "", "", "", 0},
    {"Maple", "maple", "maple"sv, "#", "", "", "\"'", "", 
     "and assuming break by catch description do done elif else end error export fi finally for from global if implies in "
     "intersect local minus mod module next not od option options or proc quit read return save stop subset then to try union "
     "use uses while xor"sv, 
     "ASSERT Array ArrayOptions CopySign DEBUG Default0 DefaultOverflow DefaultUnderflow EqualEntries FromInert Im NextAfter "
     "NumericClass NumericEvent NumericEventHandler NumericStatus OrderedNE Re Record SDMPolynom SFloatExponent SFloatMantissa "
     "Scale10 Scale2 SearchText String ToInert Unordered abs add addressof anames andmap andseq appendto array assemble assign "
     "assigned attributes cat ceil coeff coeffs conjugate convert debugopts degree denom diff disassemble divide entries eval "
     "evalb evalf evalhf evalindets evaln expand exports factorial floor frac frem frontend gc genpoly has hastype hfarray "
     "icontent igcd ilcm ilog10 indets indices iolib iquo irem iroot isqrt kernelopts lcoeff ldegree length lexorder lhs "
     "lowerbound lprint macro map max maxnorm member membertype min modp modp1 modp2 mods mul nops normal numboccur numelems "
     "numer op order ormap orseq parse piecewise pointto print readlib remove rhs round rtable rtable_elems rtable_eval "
     "rtable_indfns rtable_num_elems rtable_options rtable_redim rtable_scanblock rtable_set_indfn rtable_split_unit savelib "
     "searchtext select selectremove seq series setattribute sign sort ssystem subs subsindets subsop substring system table "
     "taylor tcoeff time timelimit traperror trunc type typematch unames unassign upperbound userinfo writeto xormap xorseq"sv, 0},
    {"Mask", "mask", "mask"sv, "//", "/*", "*/", "\"'", "", 
     "abbr acronym applet area article as aside async audio base basefont bdo big blockquote body br button canvas caption case "
     "center cite code col colgroup command datalist dd debugger define del details dfn dir div dl dt each else em embed event "
     "extends fieldset figcaption figure font footer for form frame frameset from function h1 h2 h3 h4 h5 h6 head header hgroup "
     "hr html if iframe img import include input ins kbd keygen label legend let li link log mark markdown md menu meta meter "
     "nav noframes noscript ol optgroup output param pipe pre private progress public rp rt ruby samp script section select "
     "self slot small source span static strike strong style sub summary sup switch sync table tbody td textarea tfoot th thead "
     "title tr tt ul var video wbr with xmp"sv, "address map object option time"sv, 8},
    {"MAXScript", "maxscript", "mcr"sv, "--", "/*", "*/", "\"'", "", 
     "about and animate as at black blue brown by case catch collect continue coordsys do dontcollect else exit false fn for "
     "from function global gray green if in local macroscript mapped max not of off ok on or orange parameters persistent pi "
     "plugin rcmenu red return rollout struct then throw to tool true try undefined undo unsupplied utility when where while "
     "white with x_axis y_axis yellow z_axis"sv, 
     "_nullmtl_material _nulltex _xxxx_nullmtl_material a360_cloud_rendering a360renderer acis_sat actionitemoverridemanager "
     "actionman actionpredicate activexcontrol add add_uv_texsurf__base adjustments adjustments__lume adobe_illustrator "
     "adobe_illustrator_shape adsk_area_shadow_samples adsk_base_uvgenerator adsk_bitmap adsk_bitmaptexturemap "
     "adsk_core_glossy_sampler adsk_decal adsk_environment adsk_environment_blur adsk_kelvin_2_color adsk_kelvintocolor "
     "adsk_light_default adsk_light_photometric adsk_map_lens_bokeh adsk_map_simple_bitmap adsk_map_simple_bitmap_v2 "
     "adsk_map_simple_bumpmap adsk_map_simple_bumpmap_v2 adsk_map_simple_checker adsk_map_simple_checker_v2 "
     "adsk_map_simple_color_v2 adsk_map_simple_colormap adsk_map_simple_marble adsk_map_simple_marble_v2 adsk_map_simple_noise "
     "adsk_map_simple_noise_v2 adsk_map_simple_speckle adsk_map_simple_speckle_v2 adsk_map_simple_tile adsk_map_simple_tile_v2 "
     "adsk_map_simple_wave adsk_map_simple_wave_v2 adsk_map_simple_wood adsk_map_simple_wood_v2 adsk_map_unifiedbitmap_v2 "
     "adsk_metal_cutouts_shape adsk_metal_noise_anodized adsk_mia_optimizer adsk_mrstoreelements adsk_mtl_ceramic "
     "adsk_mtl_ceramic_v2 adsk_mtl_concrete adsk_mtl_concrete_v2 adsk_mtl_glazing adsk_mtl_glazing_v2 adsk_mtl_hardwood "
     "adsk_mtl_hardwood_v2 adsk_mtl_masonrycmu adsk_mtl_masonrycmu_v2 adsk_mtl_metal adsk_mtl_metal_v2 adsk_mtl_metallicpaint "
     "adsk_mtl_metallicpaint_v2 adsk_mtl_mirror adsk_mtl_mirror_v2 adsk_mtl_plasticvinyl adsk_mtl_plasticvinyl_v2 "
     "adsk_mtl_simplegeneric adsk_mtl_simplegeneric_v2 adsk_mtl_solidglass adsk_mtl_solidglass_v2 adsk_mtl_stone "
     "adsk_mtl_stone_v2 adsk_mtl_wallpaint adsk_mtl_wallpaint_v2 adsk_mtl_water adsk_mtl_water_v2 adsk_shd_brick_spider "
     "adsk_shd_ceramic adsk_shd_ceramic_spider adsk_shd_ceramic_v2 adsk_shd_concrete adsk_shd_concrete_spider "
     "adsk_shd_concrete_v2 adsk_shd_fabric_spider adsk_shd_glazing adsk_shd_glazing_spider adsk_shd_glazing_v2 "
     "adsk_shd_hardwood adsk_shd_hardwood_spider adsk_shd_hardwood_v2 adsk_shd_lightmap adsk_shd_lightmap_v2 "
     "adsk_shd_masonrycmu adsk_shd_masonrycmu_spider adsk_shd_masonrycmu_v2 adsk_shd_metal adsk_shd_metal__blender "
     "adsk_shd_metal__blender_v2 adsk_shd_metal_spider adsk_shd_metal_v2 adsk_shd_metallicpaint_mia adsk_shd_metallicpaint_v2 "
     "adsk_shd_mirror_spider adsk_shd_plasticvinyl adsk_shd_plasticvinyl_v2 adsk_shd_solidglass adsk_shd_solidglass_spider "
     "adsk_shd_solidglass_v2 adsk_shd_sss adsk_shd_sss_v2 adsk_shd_stone adsk_shd_stone_spider adsk_shd_stone_v2 "
     "adsk_shd_wallpaint adsk_shd_wallpaint_spider adsk_shd_wallpaint_v2 adsk_shd_water_spider adsk_ss_environment "
     "adsk_tex_bricks adsk_tex_cellular adsk_tex_checker adsk_tex_gradient adsk_tex_marble adsk_tex_output adsk_tex_smoke "
     "adsk_tex_speckle adsk_tex_water adsk_tex_wood adsk_toneoplog adsk_utility_bitmap adsk_utility_bitmap_tweak "
     "adsk_utility_bool_to_int adsk_utility_bump adsk_utility_bumplookup adsk_utility_change_range adsk_utility_color_to_bool "
     "adsk_utility_colorstate adsk_utility_combine3bump adsk_utility_condition adsk_utility_contrast adsk_utility_curve "
     "adsk_utility_curvecontrol adsk_utility_elliptbump adsk_utility_ellipttex adsk_utility_falloff adsk_utility_gamma "
     "adsk_utility_genericnoise adsk_utility_int_to_float adsk_utility_intstate adsk_utility_invertscalar adsk_utility_mia "
     "adsk_utility_mia_basic adsk_utility_miadecomposer adsk_utility_mix2color adsk_utility_mix2shader adsk_utility_mix3bump "
     "adsk_utility_mix8shader adsk_utility_multimixer adsk_utility_noise adsk_utility_output adsk_utility_scalarstate "
     "adsk_utility_scale_zero_up adsk_utility_simplemixer adsk_utility_state adsk_utility_switch8color "
     "adsk_utility_switch8shader adsk_utility_texlookup adsk_utility_vectorcoords adsk_utility_vectorstate "
     "adsk_utility_xyzgenerator adt_category adt_object_manager adt_object_manager_wrapper adt_style adt_stylecomposite "
     "adt_syleleaf adtcategory adtobjmgrwrapper adtobjtranslator adtstyle adtstylecomp adv__ray_traced "
     "advanced_lighting_override advanced_ray_traced affect_region age_test alembic_export alembic_import alembiccamera "
     "alembiccontainer alembicexport alembicimport alembicobject alembicxform alpha alphamap alpharenderelement "
     "alwaysequalfilter ambient_occlusion amountchange anchor angle angleaxis anglecontrol animation_store animlayermanager "
     "animtrack anisotropic apollo_effect apollo_param_container apolloparamcontainer arbbone arbbonetrans arc "
     "arch___design__mi arch__dof___bokeh arch__environment_blur architectural architecturalmaterial area area_shadows array "
     "arrayparameter asciiexp asec_element assemblymgr asset_browser assetmanager assign_vertex_colors assignvertexcolors "
     "atf_alias_import atf_alias_importer atf_catia_v4_import atf_catia_v4_importer atf_catia_v5_import atf_catia_v5_importer "
     "atf_iges_import atf_iges_importer atf_jt_import atf_jt_importer atf_proe_import atf_proe_importer atf_solidworks_import "
     "atf_solidworks_importer atf_step_import atf_step_importer atf_ug_nx_import atf_ug_nx_importer atmosphere "
     "atmosphererenderelement atmospheric atmosphericclass atscustomdepsops atsmax atsops attachment attributedef audioclip "
     "audiofile audiofloat audiopoint3 audioposition audiorotation audioscale auto_secondary_element autobackup autocadimport "
     "autocam autodesk360 autodesk_base autodesk_map autodesk_material autodesk_point_cloud autodeskmap autodeskmaterial "
     "autodeskmaterialmanager automatic_exposure_control autosave autotangentman avi avoid_behavior avoidbehavior awning "
     "axis_helper axishelperobj background backgroundrenderelement bakeelement bakeshell base_layer base_layerbase_layer "
     "batch_prooptimizer batch_render_manager batchprooptimizer batchrendermgr beam beam__lume beauty beautyrenderelement bend "
     "bendmod bendmodwsm bevel bevel_profile bezier_color bezier_float bezier_point3 bezier_point4 bezier_position bezier_rgba "
     "bezier_rotation bezier_scale bezierdefaultparams bgndrenderelement bifold bigmatrix bigmatrixrowarray billboard binstream "
     "bipanalyzer biped biped_object biped_subanim bipedcopy bipedfskey bipedgeneric bipedkey bipedsystem bipfilter bipfixer "
     "bipslave_control bipworkbench birth birth_file birth_group birth_paint birth_script birth_texture birthgrid birthgroup "
     "birthstream birthtexture bitarray bitmap bitmap_photometric_paths bitmapcontrol bitmapio bitmaplayermanager "
     "bitmappagerdata bitmapproxymgr bitmaptex bitmaptexture blackman blend blendfilter blendmap blendrenderelement blinn "
     "blinn2 blizzard blobmesh block block_control block_manager_wrapper blockinstancefilter blockmgr blockmgrwrapper blur "
     "blur_falloff blur_fire___ver__3_03 blur_gradient blur_matte_mtl blur_onb blur_s_alpha_compositor blur_shellac "
     "blurdeflector blurdeflector_modifier blurlib blurlib__perturbation blurnoise blurwind blurwind_modifier blurwindspacewarp "
     "bmp bmpio body_cutter body_join body_object body_utility bomb bombbinding bone bonedata bonegeometry"sv, 1},
    {"mcfunction", "mcfunction", "mcfunction"sv, "#", "", "", "\"'", "", 
     "advancement align anchored as at attribute bossbar clear clone data datapack effect enchant execute experience facing "
     "fill forceload function gamemode gamerule give if in item kill locate loot particle playsound positioned recipe return "
     "ride rotated run say schedule scoreboard seed setblock spawnpoint store summon tag team teleport tellraw time title tp "
     "unless weather"sv, "", 8},
    {"Mercury", "mercury", "moo"sv, "%", "/*", "*/", "\"", "", 
     "affects_liveness all any_func any_pred atomic attach_to_io_state can_pass_as_mercury_type cc_multi cc_nondet "
     "check_termination det does_not_affect_liveness does_not_terminate doesnt_affect_liveness end_module erroneous errorneous "
     "external fact_table failure false finalise finalize foreign_code foreign_decl foreign_enum foreign_export "
     "foreign_export_enum foreign_import_module foreign_proc foreign_type func implementation import_module impure "
     "include_module initialise initialize inline inst instance interface is local loop_check may_call_mercury may_duplicate "
     "may_modify_trail may_not_duplicate maybe_thread_safe memo minimal_model mode module multi mutable no no_inline no_sharing "
     "nondet not_thread_safe obsolete or_else pragma pred promise promise_equivalent_clauses promise_pure promise_semipure pure "
     "require__switch_armsdet require__switch_armsmulti require_cc_multi require_cc_nondet require_complete_switch require_det "
     "require_erroneous require_errorneous require_failure require_multi require_nondet require_semidet semidet semidet_succeed "
     "semipure sharing solver some source_file stable succeed tabled_for_io terminates thread_safe trace trailed true type "
     "type_spec typeclass unknown_sharing untrailed use_module where will_not_call_mercury will_not_modify_trail "
     "will_not_throw_exception yes"sv, "", 0},
    {"MeTTa", "metta", "metta"sv, ";", "", "", "\"", "", "False True bind! case function if import! include let match pragma! return"sv, "Atom Bool Expression Grounded Number String Symbol Type Variable"sv, 0},
    {"MiniD", "minid", "minid"sv, "//", "/*", "*/", "\"'", "", 
     "as assert break case catch class continue default do else false finally for foreach function global if import in is local "
     "module namespace null return scope super switch this throw true try vararg while with yield"sv, "", 0},
    {"MiniZinc", "minizinc", "mzn"sv, "%", "", "", "\"", "", 
     "ann annotation constraint diff div else elseif endif enum exists false for forall function if in include intersect let "
     "maximize minimize mod not of op opt output par predicate record satisfy solve subset superset symdiff test then true type "
     "union var where xor"sv, "any array bool float int list set string tuple"sv, 0},
    {"MiniZinc Data", "minizinc-data", "dzn"sv, "%", "", "", "\"", "", 
     "ann annotation constraint diff div else elseif endif enum exists false for forall function if in include intersect let "
     "maximize minimize mod not of op opt output par predicate record satisfy solve subset superset symdiff test then true type "
     "union var where xor"sv, "any array bool float int list set string tuple"sv, 0},
    {"Mint", "mint", "mint"sv, "//", "/*", "*/", "\"'", "", 
     "@documentation @format @keyframes @svg as case catch component connect const decode else encode enum exposing false "
     "finally for fun get global if module next of or parallel property provider record routes sequence state store style suite "
     "test true try use using when where with"sv, "", 0},
    {"mIRC Script", "mirc-script", "mrc"sv, ";", "", "", "\"", "", 
     "$abook $abs $acos $active $activecid $activewid $adate $address $addtok $addtokcs $adiircexe $adiircini $adilang $admnick "
     "$agent $agentname $agentstat $agentver $album $alias $and $anick $ansi2mirc $aop $appactive $appbits $appstate $artist "
     "$asc $asctime $asin $atan $audio $auto $avoice $away $awaymsg $awaytime $banlist $banmask $base $battery $batteryp $beta "
     "$bfind $bindip $bitoff $biton $bitrate $bits $bname $bnick $boldify $builddate $bvar $bwdown $bwdownb $bwname $bwrec "
     "$bwrecb $bwsent $bwsentb $bwspeed $bwup $bwupb $bytes $calc $calias $caller $cancel $cb $cd $ceil $chan $chanmodes "
     "$channel $chantypes $chat $chr $cid $clevel $click $cmdbox $cmdline $cnick $color $colour $com $comcall $comchan $comchar "
     "$comerr $comment $compact $compress $comval $cos $cosh $count $countcs $cpucache $cpucount $cpuident $cpuload $cpumhz "
     "$cpuname $cpuvendor $cr $crc $creq $crlf $ctime $ctimer $ctrlenter $date $day $daylight $dbuh $dbuw $dccignore $dccport "
     "$dde $ddename $debug $decode $decompress $decrypt $deltok $devent $dialog $did $didreg $didtok $didwm $dir $disk "
     "$diskfree $diskmenu $disktotal $dlevel $dll $dllcall $dname $dns $dock $dockpanels $donotdisturb $dotnet $download "
     "$downloaderr $dqwindow $duration $ebeeps $editbox $editboxhistory $email $emailaddr $emoticons $encode $encodingmenu "
     "$encrypt $envvar $error $eval $evalnext $event $eventid $eventparms $eventtarget $exec $exists $exiting $false $feof "
     "$ferr $fgetc $file $filename $filtered $finddir $finddirn $findfile $findfilen $findtok $findtokcs $fline $flinen $floor "
     "$font $fopen $fread $frequency $fromeditbox $fserv $fserve $fulladdress $fulldate $fullname $fullscreen $fulltitle $genre "
     "$get $getdir $getdot $gettok $gfx $gfxram $globalidle $gmt $group $halted $hash $height $hexcolor $hfile $hfind $hget "
     "$highlight $hmac $hmatch $hnick $host $hotline $hotlinepos $hotlink $hotp $hregex $hypot $iaddress $ial $ialchan $ibl "
     "$ident $idle $iel $ifmatch $ifmatch2 $ignore $iif $iil $inellipse $ini $inick $initopic $inmode $inmp3 $inpaste $inpoly "
     "$input $inrect $inroundrect $insert $instok $int $intersect $invitemenu $inwho $ip $iptype $iql $ircv3caps $isadmin "
     "$isalias $isbit $isdde $isdir $isfile $isid $islower $istok $istokcs $isupper $isutf $iswine $kblayout $keychar "
     "$keylocked $keyrpt $keyval $knick $lactive $lactivecid $lactivewid $lag $layer $left $leftwin $leftwincid $leftwinwid "
     "$len $length $level $lf $line $lineheight $lines $link $lock $locked $lof $log $log10 $logdir $logstamp $logstampfmt "
     "$longfn $longip $loop $lower $lquitmsg $ltimer $maddress $mask $matchkey $matchtok $matchtokcs $max $maxlenl $maxlenm "
     "$maxlens $md5 $me $memfree $memfreep $memtotal $menu $menubar $menucontext $menuicon $menutype $mid $mididir $min "
     "$mircexe $mircini $mkfn $mklogfn $mknickfn $mnick $mode $modefirst $modelast $modespl $motherboard $mp3 $mp3dir $msfile "
     "$msgstamp $msgtags $msgx $muted $mversion $naddress $nadmnick $network $newnick $nhnick $nick $nickcolumn $nickmode $no "
     "$nofile $nonick $nopath $nopnick $noqt $not $notags $notify $null $numeric $numtok $nvnick $ocolor $ok $onick $online "
     "$onlineserver $onlinetotal $onpoly $opnick $or $ord $os $osbits $osbuild $osedition $osidle $osinstalldate $osmajor "
     "$osminor $osname $osservicepack $osversion $parms $parseline $parsetype $parseutf $passivedcc $pcre $percentl $percentp "
     "$pi $pic $play $playcount $player $playerhandle $plugins $pnick $port $portable $portfree $pos $poscs $position $powmod "
     "$prefix $prefixctcp $prefixemote $prefixsys $prefixuser $progress $prop $protect $puttok $qt $query $quickconnect "
     "$quitmessage $r $raddress $rand $randomcolors $rands $rating $rawbytes $rawmsg $rawmsgx $read $readini $readn $realname "
     "$regerrstr $regex $regml $regmlex $regsub $regsubex $remote $remove $removecs $remtok $remtokcs $replace $replacecs "
     "$replacex $replacexcs $reptok $reptokcs $result $rgb $right $rnick $round $samepath $scid $scon $screen $screenb $screenh "
     "$screenhz $screenshot $screenw $script $scriptline $scripts $sdir $send $server $serverip $servertarget $servervars "
     "$sfile $sfstate $sha1 $sha2 $sha256 $sha384 $sha512 $shortfn $show $signal $sin $sinh $site $size $slapsmenu $sline "
     "$snick $snicks $snotify $sock $sockbr $sockerr $sockname $song $songpath $sorttok $sorttokcs $sound $speak $spellcheck "
     "$sqrt $sreq $ssl $sslcertremotesha1 $sslcertremotesha256 $sslcertsha1 $sslcertsha256 $sslcertvalid $ssldll $ssllibdll "
     "$sslready $sslversion $starting $status $statusbar $str $strip $stripped $style $submenu $switchbar $sysdir $tan $tanh "
     "$target $tempfn $ticks $ticksqpc $timeout $timer $timestamp $timestampfmt $timezone $tip $tips $title $titlebar $token "
     "$toolbar $topic $topicbox $totaltracks $totp $track $treebar $true $trust $ulevel $ulist $unsafe $updating $updays "
     "$uphours $upmins $upper $uptime $url $urlget $usermode $username $utfdecode $utfencode $v1 $v2 $var $vc $vcmd $vcmdstat "
     "$vcmdver $version $vnick $vol $volume $volumeb $volumep $wavedir $wid $width $wildsite $wildtok $wildtokcs $window "
     "$wmiquery $wrap $xor $year $yes $zip $ziperr @command @const @constant @copyright @event @experimental @global "
     "@identifier @ignore @license @nobadges @parameter @switch abook aclear action advertise ajinvite alias aline allnick ame "
     "amsg anick aop aquit auser auto autoconnect autojoin avoice away back background ban banlist bcopy beep betaup bin2txt "
     "bindip box bread break breplace bset btrunc bunset button bw bwrite channel channels charset check clear clearall "
     "clearial cline clipboard close closemsg cnick color colour combo comclose comlist comopen comreg config continue copy "
     "creq ctcp ctcpreply ctcps cycleall dcc dccserver dclick dde ddeserver debug dec dehalfop deop describe desop devoice "
     "dialog did didtok disable disconnect dlevel dline dll"sv, "list on option set size text timestamp"sv, 1},
    {"MLIR", "mlir", "mlir"sv, "//", "/*", "*/", "\"'", "", "affine_map affine_set dense false opaque sparse true"sv, "bf16 complex f128 f16 f32 f64 f80 index memref none tensor tuple unit vector"sv, 0},
    {"Modelica", "modelica", "mo"sv, "//", "/*", "*/", "\"'", "", 
     "algorithm annotation block break class connect connector constant constrainedby der discrete each else elseif elsewhen "
     "encapsulated end enumeration equation exit expandable extends external false final firstTick flow for function if import "
     "impure in initial inner input interval loop model nondiscrete operator outer output package parameter partial protected "
     "public pure record redeclare replaceable return stream then true type when while within"sv, 
     "AssertionLevel Boolean Clock Connections ExternalObject Integer Real StateSelect String abs acos actualStream array asin "
     "assert atan atan2 backSample cardinality cat ceil change cos cosh cross delay diagonal div edge exp fill floor "
     "getInstanceName hold homotopy identity inStream integer inverse isPresent linspace log log10 matrix max min mod ndims "
     "noClock noEvent ones outerProduct pre previous product reinit rem rooted sample scalar semiLinear shiftSample sign sin "
     "sinh size skew smooth spatialDistribution sqrt subSample sum superSample symmetric tan tanh terminal terminate time "
     "transpose vector zeros"sv, 0},
    {"Modula-3", "modula-3", "i3 ig m3 mg"sv, "", "(*", "*)", "\"", "", 
     "ABS ADR ADRSIZE AND AS BEGIN BITSIZE BRANDED BY BYTESIZE CARDINAL CASE CEILING CONST DEC DISPOSE DIV DO ELSE ELSIF END "
     "EVAL EXCEPT EXCEPTION EXIT EXPORTS EXTENDED FALSE FINALLY FIRST FLOOR FOR FROM GENERIC IF IMPORT IN INC INTERFACE ISTYPE "
     "LAST LOCK LONGCARD LONGINT LONGREAL LOOP LOOPHOLE MAX METHODS MIN MOD MODULE MUTEX NARROW NEW NIL NOT NULL OF OR ORD "
     "OVERRIDES PROCEDURE RAISE RAISES READONLY RECORD REF REFANY REPEAT RETURN REVEAL ROOT ROUND SUBARRAY THEN TO TRUE TRUNC "
     "TRY TYPE TYPECASE TYPECODE UNSAFE UNTIL UNTRACED VAL VALUE VAR WHILE WITH"sv, "ADDRESS ANY ARRAY BITS BOOLEAN CHAR FLOAT INTEGER NUMBER OBJECT REAL SET TEXT"sv, 0},
    {"Module Management System", "module-management-system", "mms mmk /descrip.mmk /descrip.mms"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Monkey", "monkey", "monkey monkey2"sv, "'", "", "", "\"", "", 
     "Abstract Case Catch Continue Default EachIn Else ElseIf End EndIf Exit Extern Final For Forever If Inline Module Next "
     "Private Property Public Repeat Return Select Step Then Throw To Try Until Wend While"sv, "Array Bool False Float Int Null Object Self String Super True Void"sv, 0},
    {"Monkey C", "monkey-c", "", "//", "/*", "*/", "\"'", "", 
     "LN10 LN2 LOG10E LOG2E Math NaN PI SQRT1_2 SQRT2 and as break case catch class const continue default do else enum extends "
     "false finally for function has hidden if import initialize instanceof module new not null or private protected public "
     "return static switch throw true try typedef using var while"sv, 
     "Array Boolean Char Dictionary Double Float Long Method Null Number Object String Symbol System Void WeakReference this "
     "void"sv, 0},
    {"Moocode", "moocode", "", "//", "/*", "*/", "\"'", "", 
     "break continue else elseif endfor endfork endif endtry endwhile except finally for fork if in return try while"sv, "length random"sv, 0},
    {"MoonBit", "moonbit", "mbt /moon.pkg /pkg.generated.mbti"sv, "//", "", "", "\"'", "", 
     "and as async break catch const continue declare defer derive else enum errdefer extenum extern false fn for guard if impl "
     "import in is let letrec lexmatch lexscan loop match mut nobreak nocancel noraise priv pub raise readonly recur return "
     "struct suberror test trait true try type type! using where while with"sv, "Compare Default Eq FromJson Hash Show ToJson"sv, 0},
    {"MoonScript", "moonscript", "moon"sv, "--", "", "", "\"'", "", 
     "and break class do else elseif export extends false for from if import in nil not or return super switch then true using "
     "when while with"sv, 
     "_G _VERSION assert collectgarbage dofile error getmetatable ipairs load loadfile next pairs pcall print rawequal rawget "
     "rawlen rawset require select self setmetatable tonumber tostring type warn xpcall"sv, 0},
    {"MQL4", "mql4", "mq4 mqh"sv, "//", "/*", "*/", "\"'", "", 
     "Ask Bars Bid Close Digits High Low Open Point Time Volume _Digits _LastError _Period _Point _RandomSeed _StopFlag _Symbol "
     "_UninitReason input"sv, 
     "NULL bool char color datetime double false float int long nullptr short string true uchar uint ulong ushort void"sv, 0},
    {"MQL5", "mql5", "mq5"sv, "//", "/*", "*/", "\"'", "", 
     "Ask Bars Bid Close Digits High Low Open Point Time Volume _Digits _LastError _Period _Point _RandomSeed _StopFlag _Symbol "
     "_UninitReason input"sv, 
     "NULL bool char color datetime double false float int long nullptr short string true uchar uint ulong ushort void"sv, 0},
    {"mupad", "mupad", "mu"sv, "//", "/*", "*/", "\"'", "", 
     "axiom begin break case category delete do domain downto elif else end end_axiom end_case end_category end_domain end_for "
     "end_if end_proc end_repeat end_while for frame from if inherits local next of option otherwise proc repeat save step then "
     "to until while"sv, "dom procname"sv, 0},
    {"Nearley", "nearley", "ne nearley"sv, "#", "", "", "\"'", "", "@builtin @include @lexer null"sv, "", 0},
    {"Nemerle", "nemerle", "", "//", "/*", "*/", "\"'", "", 
     "abstract as assert base catch checked class def delegate do else enum event extern false finally for foreach fun get if "
     "ignore implements in interface internal is lock macro match module mutable namespace new null out override params private "
     "protected public ref repeat sbyte sealed static struct syntax this throw true try type typeof ulong unchecked unless "
     "ushort using variant virtual volatile when while with"sv, "array bool byte char decimal double float int list long object set short string uint void"sv, 0},
    {"NEON", "neon", "neon"sv, "#", "", "", "\"'", "", "FALSE False NO NULL No Null OFF ON Off On TRUE True YES Yes false no null off on true yes"sv, "", 0},
    {"nesC", "nesc", "nc"sv, "//", "/*", "*/", "\"'", "", 
     "abstract as async atomic call command component components configuration event extends generic implementation includes "
     "interface module new norace post provides signal task uses"sv, 
     "NULL false nullptr nx_int16_t nx_int32_t nx_int64_t nx_int8_t nx_struct nx_uint16_t nx_uint32_t nx_uint64_t nx_uint8_t "
     "nx_union true"sv, 0},
    {"NetLinx", "netlinx", "axs axi"sv, "//", "/*", "*/", "\"'", "", 
     "active awake break button_event call case channel_event clear_buffer command constant create_buffer create_multi_buffer "
     "data_event default define_call define_function else endif false for hold if ifdef ifndef include level_event local_var "
     "long_while medium_while non_volatile offline onerror online persistent pragma push rebuild_event release return select "
     "stack_var standby switch system_call true volatile while"sv, "char dev devchan double float integer long sinteger slong widechar"sv, 1},
    {"NetLogo", "netlogo", "nlogo"sv, ";", "", "", "\"", "lisp", "", "", 0},
    {"NewLisp", "newlisp", "", ";", "", "", "\"", "", 
     "@ abort abs acos acosh add address amb and append append-file apply args array array-list array? asin asinh assoc atan "
     "atan2 atanh atom? base64-dec base64-enc bayes-query bayes-train begin beta betai bind binomial bits callback case catch "
     "ceil change-dir char chop class clean close command-event cond cons constant context context? copy copy-file cos cosh "
     "count cpymem crc32 crit-chi2 crit-z current-line curry date date-list date-parse date-value debug dec def-new default "
     "define define-macro delete delete-file delete-url destroy det device difference directory directory? div do-until "
     "do-while doargs dolist dostring dotimes dotree dump dup empty? encrypt ends-with env erf error-event eval eval-string "
     "exec exists exit exp expand explode extend factor fft file-info file? filter find find-all first flat float float? floor "
     "flt fn for for-all fork format fv gammai gammaln gcd get-char get-float get-int get-long get-string get-url global "
     "global? if if-not ifft import inc index inf? int integer integer? intersect invert irr join lambda lambda-macro lambda? "
     "last last-error legal? length let letex letn list list? load local log lookup lower-case macro? main main-args make-dir "
     "map mat match max member min mod module mul multiply nan? net-accept net-close net-connect net-error net-eval "
     "net-interface net-ipv net-listen net-local net-lookup net-packet net-peek net-peer net-ping net-receive net-receive-from "
     "net-receive-udp net-select net-send net-send-to net-send-udp net-service net-sessions new nil nil? normal not now nper "
     "npv nth null? number? open or ostype pack parse parse-date peek pipe pmt pop pop-assoc post-url pow prefix pretty-print "
     "primitive? print println prob-chi2 prob-z process prompt-event protected? push put-url pv quote quote? rand random "
     "randomize read read-char read-expr read-file read-key read-line read-utf8 reader-event real-path receive ref ref-all "
     "regex regex-comp remove-dir rename-file replace reset rest reverse rotate round save search seed seek select self "
     "semaphore send sequence series set set-locale set-ref set-ref-all setf setq sgn share signal silent sin sinh sleep slice "
     "sort source spawn sqrt starts-with string string? sub swap sym symbol? symbols sync sys-error sys-info tan tanh term "
     "throw throw-error time time-of-day timer title-case trace trace-highlight transpose tree trim true true? unicode unify "
     "unique unless unpack until upper-case utf8 utf8len uuid wait-pid when while write write-char write-file write-line "
     "xfer-event xml-error xml-parse xml-type-tags zero?"sv, "", 1},
    {"Nickel", "nickel", "ncl"sv, "#", "", "", "\"'", "", "default doc else forall force fun if import in let match priority rec then"sv, "Array Bool Dyn Number String optional"sv, 0},
    {"Nit", "nit", "nit"sv, "#", "", "", "\"'", "", 
     "__debug__ abort abstract and as assert break class continue do else end enum extern false for fun if implies import in "
     "init interface intern intrude is isa isset label loop module new not null nullable once or package private protected "
     "public readable redef return self super then true type universal var while writable"sv, "", 0},
    {"NMODL", "nmodl", "", ":", "", "", "\"'", "", "", "", 0},
    {"NSIS", "nsis", "nsi nsh"sv, ";", "", "", "\"", "", 
     "abort addbrandingimage addsize allowrootdirinstall allowskipfiles autoclosewindow bgfont bggradient brandingtext "
     "bringtofront call callinstdll caption changeui checkbitmap clearerrors completedtext componenttext copyfiles crccheck "
     "createdirectory createfont createshortcut delete deleteinisec deleteinistr deleteregkey deleteregvalue detailprint "
     "detailsbuttontext dirshow dirtext dirvar dirverify disabledbitmap enabledbitmap enablewindow enumregkey enumregvalue exch "
     "exec execshell execwait expandenvstrings file filebufsize fileclose fileerrortext fileopen fileread filereadbyte fileseek "
     "filewrite filewritebyte findclose findfirst findnext findwindow flushini function functionend getcurinsttype "
     "getcurrentaddress getdlgitem getdllversion getdllversionlocal geterrorlevel getfiletime getfiletimelocal getfullpathname "
     "getfunctionaddress getinstdirerror getlabeladdress gettempfilename goto hidewindow icon ifabort iferrors iffileexists "
     "ifrebootflag ifsilent initpluginsdir installbuttontext installcolors installdir installdirregkey instprogressflags "
     "insttype insttypegettext insttypesettext intcmp intcmpu intfmt intop iswindow langstring langstringup licensebkcolor "
     "licensedata licenseforceselection licenselangstring licensetext loadlanguagefile lockwindow logset logtext messagebox "
     "miscbuttontext name nop outfile page pageex pageexend plugindir pop push quit readenvstr readinistr readregdword "
     "readregstr reboot regdll rename requestexecutionlevel reservefile return rmdir searchpath section sectiondivider "
     "sectionend sectiongetflags sectiongetinsttypes sectiongetsize sectiongettext sectiongroup sectiongroupend sectionin "
     "sectionsetflags sectionsetinsttypes sectionsetsize sectionsettext sendmessage setautoclose setbrandingimage setcompress "
     "setcompressionlevel setcompressor setcompressordictsize setctlcolors setcurinsttype setdatablockoptimize setdatesave "
     "setdetailsprint setdetailsview seterrorlevel seterrors setfileattributes setfont setoutpath setoverwrite setpluginunload "
     "setrebootflag setshellvarcontext setsilent setstaticbkcolor showinstdetails showuninstdetails showwindow silentinstall "
     "silentuninstall sleep spacetexts strcmp strcmps strcpy strlen subcaption subsection subsectionend uninstallbuttontext "
     "uninstallcaption uninstallexename uninstallicon uninstallsubcaption uninstalltext uninstpage uninstpageex uninstpageexend "
     "unregdll var viaddversionkey viproductversion windowicon writeinistr writeregbin writeregdword writeregexpandstr "
     "writeregstr writeuninstaller xpstyle"sv, "", 1},
    {"NWScript", "nwscript", "nss"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"Oberon", "oberon", "ob2"sv, "", "(*", "*)", "\"", "", 
     "ABS ADDRES ADR AND BEGIN BITSET BY CAP CARDINAL CASE CHR CONST DEC DISPOSE DIV DO DOWNTO ELSE ELSIF END EXCL EXIT EXPORT "
     "FALSE FOR FORWARD FROM GOTO HALT HIGH IF IMPORT IN INC INCL LABEL LONGCARD LONGINT LONGREAL LONGWORD LOOP MOD MODULE NEW "
     "NIL NOT NULLPROC ODD OF OR ORD POINTER PROC PROCEDURE QUALIFIED RECORD REPEAT RETURN SHORTADDR SHORTCARD SHORTINT THEN TO "
     "TRUE TRUNC TYPE UNTIL VAL VAR VSIZE WHILE WITH WORD"sv, "ARRAY BOOLEAN BYTE CHAR FLOAT INTEGER REAL SET SIZE"sv, 0},
    {"Objective-J", "objective-j", "j sj"sv, "//", "/*", "*/", "\"'", "", 
     "ABS ACOS ASIN ATAN ATAN2 CEIL COS E EXP FALSE FLOOR Infinity LN10 LN2 LOG10E LOG2E MAX MIN NO NULL NaN Nil PI PI2 PI_2 "
     "POW RAND ROUND SIN SQRT SQRT1_2 SQRT2 TAN TRUE YES __proto__ break case catch continue default delete do else false "
     "finally for function if in instanceof new nil null prototype return switch throw true try typeof undefined var void while "
     "with"sv, 
     "Array BOOL Boolean Date Error Function IBAction IBOutlet Math Number Object RegExp SEL String Symbol bool boolean char "
     "decodeURI decodeURIComponent document double encodeURI encodeURIComponent eval float globalThis id int isFinite isNaN "
     "long parseFloat parseInt self short signed super this unsigned window"sv, 0},
    {"Omgrofl", "omgrofl", "omgrofl"sv, "", "", "", "\"'", "", "", "", 8},
    {"OMNeT++ NED", "omnetpp-ned", "ned"sv, "//", "/*", "*/", "\"'", "", 
     "allowunconnected ask channel channelinterface connections const default extends false for gates if import index inf inout "
     "input like module moduleinterface nan network null nullptr output package parameters parent property simple sizeof "
     "submodules this true typename types undefined volatile xml"sv, "bool double int object string"sv, 0},
    {"ooc", "ooc", "ooc"sv, "//", "/*", "*/", "\"'", "", 
     "abstract as break case class const continue do else extends extern fallthrough false final for from func if implement "
     "import in include inline interface new null operator proto return static super switch this true use version while"sv, "", 0},
    {"Opa", "opa", "opa"sv, "//", "/*", "*/", "\"'", "", 
     "and as begin case client css database db do else end external forall function if import match module or package parser "
     "rec server then type val with xml_parser"sv, "", 0},
    {"Opal", "opal", "opal"sv, "--", "", "", "\"'", "", 
     "COMPLETELY DATA DEF ELSE FI FUN IF IMPLEMENTATION IN LET ONLY OTHERWISE SIGNATURE SORT THEN TYPE WHERE and not or"sv, 
     "AEntry AEntryNE AcceleratorC AcceleratorF AnonPair AnonQuadruple AnonTriple Array ArrayConv ArrayFilter ArrayFold "
     "ArrayMap ArrayReduce Arrays BSTree BSTreeCompare BSTreeConv BSTreeFilter BSTreeIndex BSTreeMap BSTreeMapEnv BSTreeReduce "
     "BSTreeZip BTUnion BTUnionConv Bag BagConv BagFilter BagFold BagMap BagReduce Bags BasicIO Basics BinFile BinStream Bitset "
     "BitsetConv BitsetFilter BitsetFold BitsetMap BitsetReduce Bool BoolConv Char CharConv Com ComAction ComAgent ComAgentConv "
     "ComCheck ComCheckWin ComCheckWinData ComChoice ComCompose ComConv ComMap ComPairCompose ComSemaphor ComSeqAction "
     "ComSeqMap ComSeqReduce ComService ComServiceConv ComState ComStateWith ComTimeout ComTripleCompose Commands Compose "
     "ComposePair ComposePar ComposeQuadruple ComposeTriple Constant ConstantPair Control Curry DArray DArrayConv DArrayFilter "
     "DArrayFold DArrayMap DArrayReduce Denotation Distributor Dotfix Dyn DynConv Env File FileConv FileName FileSystem "
     "FileSystemConv FileSystemFun Flip Fmt FmtArray FmtBasicTypes FmtDebug FmtMap FmtOption FmtPair FmtSeq FmtSet Funct "
     "FunctConv Greek Heap HeapCompare HeapConv HeapFilter HeapIndex HeapMap HeapMapEnv HeapReduce HeapZip ISeq ISeqConv "
     "ISeqFilter ISeqIndex ISeqMap ISeqMapEnv ISeqSort ISeqUnreduce ISeqZip Identity IndexingOfTrees InducedRel Int IntConv "
     "Latin1 LineFormat Map MapByBST MapByBSTCompose MapByBSTConv MapByBSTFilter MapByBSTInvert MapByBSTMap MapByBSTReduce "
     "MapByOS MapByOSCompose MapByOSConv MapByOSFilter MapByOSInvert MapByOSMap MapByOSReduce MapCompose MapConv MapEntry "
     "MapEntryNE MapFilter MapInvert MapMap MapNotForUserPurpose MapReduce Maps MaxStrongComp Nat NatConv NatMap NatMapConv "
     "NatMapFilter NatMapMap NatMapNotForUserPurpose NatMapReduce NatMaps NatSets Option OptionCompare OptionConv OptionMap "
     "OrderingByInjection OrderingByLess Pair PairCompare PairConv PairMap ParserL ParserLBasic ParserLCombinator "
     "ParserLCompose ParserLMap Predicate PrintableChar Process ProcessArgs ProcessComInterrupt ProcessConnect ProcessConv "
     "ProcessCtrl ProcessCtrlConv ProcessCtrlFun ProcessInterrupt ProcessMonitor Quadruple QuadrupleConv QuadrupleMap Random "
     "ReadLine Real RealConv Rel RelCmp RelCmpConv RelCompose RelConv RelFilter RelHomog RelInvert RelMap RelNotForUserPurpose "
     "RelReduce Seq SeqCompare SeqConv SeqEntry SeqEntryNE SeqFilter SeqFold SeqIndex SeqMap SeqMapEnv SeqOfSeq SeqReduce "
     "SeqSort SeqZip Seqs Set SetByBST SetByBSTConstr SetByBSTConv SetByBSTFilter SetByBSTFold SetByBSTMap SetByBSTMapEnv "
     "SetByBSTOfSetByBST SetByBSTReduce SetByPred SetByPredConstr SetByPredConv SetByPredFilter SetConstr SetConv SetEntry "
     "SetEntryNE SetFilter SetFold SetMap SetMapEnv SetOfSet SetReduce SetTopSort Sets Signal SignalConv SmallReal Stream "
     "String StringConv StringFilter StringFold StringFormat StringIndex StringMap StringMapSeq StringReduce StringScan Strings "
     "Subrel SubrelConv Tcl Time TimeConv Tk Tree TreeCompare TreeConv TreeFilter TreeIndex TreeMap TreeMapEnv TreeReduce "
     "TreeZip Triple TripleConv TripleMap Union2 Union2Conv Union3 Union3Conv Union4 Union4Conv UnixFailures UserAndGroup "
     "UserAndGroupConv UserAndGroupFun Void VoidConv Wait WaitConv WinAppl WinButton WinCanvas WinCanvasEditor WinConfig "
     "WinEmitter WinEvent WinFontMetrics WinImage WinInternal WinMenu WinRegulator WinScrollbar WinScroller WinSelector WinTag "
     "WinTclTk WinText WinTextEditor WinView WinWindow Windows"sv, 0},
    {"OpenEdge ABL", "openedge-abl", "", "//", "/*", "*/", "\"'", "", 
     "abs absolute accelerator accept-changes accept-row-changes accum accumulate across active active-form active-window actor "
     "add add-buffer add-calc-col add-calc-column add-columns-from add-events-proc add-events-procedure add-fields-from "
     "add-first add-header-entry add-index-field add-interval add-last add-like-col add-like-column add-like-field "
     "add-like-index add-new-field add-new-index add-rel add-relation add-schema-location add-source-buffer add-super-proc "
     "add-super-procedure adm-data advise after-buffer after-rowid after-table alert-box alias all allow-column-searching "
     "allow-replication alter alternate-key always-on-top ambig ambiguous analyz analyze and ansi-only anywhere append "
     "append-child appl-alert appl-alert-boxes appl-context-id application apply apply-callback appserver-info "
     "appserver-password appserver-userid array-m array-message as asc ascending ask-overwrite assembly assign "
     "async-request-count async-request-handle asynchronous at attach attach-data-source attached-pairlist attr attr-space "
     "attribute-names audit-control audit-enabled audit-event-context audit-policy authentication-failed authorization "
     "auto-comp auto-completion auto-delete auto-delete-xml auto-end-key auto-endkey auto-go auto-ind auto-indent auto-resize "
     "auto-ret auto-return auto-synchronize auto-val auto-validate auto-z auto-zap automatic avail available available-formats "
     "ave average avg back background backward backwards base-ade base-key basic-logging batch batch-mode batch-size "
     "before-buffer before-h before-hide before-rowid before-table begin-event-group begins bell between bgc bgcolor big-endian "
     "binary bind bind-where blank block-iteration-display border-b border-bottom-chars border-bottom-p border-bottom-pixels "
     "border-l border-left-chars border-left-p border-left-pixels border-r border-right-chars border-right-p "
     "border-right-pixels border-t border-top-chars border-top-p border-top-pixels both bottom box box-select box-selectable "
     "break browse buffer buffer-chars buffer-comp buffer-compare buffer-copy buffer-create buffer-delete buffer-field "
     "buffer-handle buffer-lines buffer-n buffer-name buffer-releas buffer-release buffer-validate buffer-value button buttons "
     "by by-pointer by-reference by-value by-variant-point by-variant-pointer bytes-read bytes-written cache cache-size call "
     "call-name call-type can-crea can-create can-dele can-delete can-do can-find can-query can-read can-set can-writ can-write "
     "cancel-break cancel-button cancel-requests cancelled caps careful-paint case case-sen case-sensitive cast catch cdecl "
     "center centered chained character character_length charset check checked child-buffer child-num choose chr class "
     "class-type clear clear-appl-context clear-log clear-select clear-selection clear-sort-arrow clear-sort-arrows "
     "client-connection-id client-principal client-tty client-type client-workstation clipboard clob clone-node close close-log "
     "code codebase-locator codepage codepage-convert col col-of collate colon colon-align colon-aligned color color-table "
     "column-bgc column-bgcolor column-codepage column-dcolor column-fgc column-fgcolor column-font column-lab column-label "
     "column-movable column-of column-pfc column-pfcolor column-read-only column-resizable column-sc column-scrolling columns "
     "com-handle com-self combo-box command compare compares compile compiler complete config-name connect connected "
     "constructor contents context context-help context-help-file context-help-id context-pop context-popup control control-box "
     "control-fram control-frame convert convert-to-offs convert-to-offset copy-dataset copy-lob copy-sax-attributes "
     "copy-temp-table count count-of cpcase cpcoll cpint cpinternal cplog cpprint cprcodein cprcodeout cpstream cpterm crc-val "
     "crc-value create create-like create-like-sequential create-node create-node-namespace create-result-list-entry "
     "create-test-file current current-changed current-column current-env current-environment current-iteration current-lang "
     "current-language current-query current-result-row current-row-modified current-value current-window current_date curs "
     "cursor cursor-char cursor-line cursor-offset da data-b data-bind data-entry-ret data-entry-return data-rel data-relation "
     "data-source data-source-complete-map data-source-modified data-source-rowid data-t data-type database dataservers dataset "
     "dataset-handle date-f date-format datetime-tz day db-references db-remote-host dbcodepage dbcollation dbname dbparam "
     "dbrest dbrestrictions dbtaskid dbtype dbvers dbversion dcolor dde dde-error dde-i dde-id dde-item dde-name dde-topic "
     "deblank debu debug debug-alert debug-list debugger dec decimals declare declare-namespace decrypt def default "
     "default-buffer-handle default-but default-button default-commit default-ex default-extension default-noxl default-noxlate "
     "default-string default-value default-window define define-user-event-manager defined delete delete-char "
     "delete-current-row delete-header-entry delete-line delete-node delete-result-list-entry delete-selected-row "
     "delete-selected-rows delimiter desc descending descript description deselect-focused-row deselect-rows "
     "deselect-selected-row destructor detach-data-source dialog-box dictionary dir directory disable disable-auto-zap "
     "disable-connections disable-dump-triggers disable-load-triggers disabled discon disconnect disp display display-message "
     "display-t display-timezone display-type distinct do domain-description domain-name domain-type dos down drag-enabled drop "
     "drop-down drop-down-list drop-target dump dump-logging-now dynamic dynamic-cast dynamic-current-value dynamic-func "
     "dynamic-function dynamic-new dynamic-next-value each echo edge edge-chars edge-p edge-pixels edit-can-paste edit-can-undo "
     "edit-clear edit-copy edit-cut edit-paste edit-undo editing editor else empty empty-dataset empty-temp-table enable "
     "enable-connections enabled encode encoding encrypt encrypt-audit-mac-key encryption-salt end end-document end-element "
     "end-event-group end-file-drop end-key end-user-prompt endkey entered entry entry-types-list eq error error-col "
     "error-column error-object-detail error-row error-stack-trace error-stat error-status error-string escape etime "
     "event-group-id event-procedure event-procedure-context event-t event-type events except exclusive exclusive-id "
     "exclusive-lock exclusive-web exclusive-web-user execute execution-log exists exp expand expandable expire explicit export "
     "export-principal extended extent external extract false fetch fetch-selected-row fgc fgcolor field fields file "
     "file-create-d file-create-date file-create-t file-create-time file-info file-information file-mod-d file-mod-date "
     "file-mod-t file-mod-time file-name file-off file-offset file-size file-type filename fill fill-in fill-mode "
     "fill-where-string filled filters final finally find find-by-rowid find-case-sensitive find-current find-first find-global "
     "find-last find-next-occurrence find-prev-occurrence find-select find-unique find-wrap-around finder first first-async "
     "first-async-request first-buffer first-child first-column first-data-source first-dataset first-form first-object "
     "first-of first-proc first-procedure first-query first-serv first-server first-server-socket first-socket first-tab-i "
     "first-tab-item fit-last-column fix-codepage fixed-only flat-button focus focused-row focused-row-selected font font-table "
     "for force-file fore foreground foreign-key-hidden form form-input form-long-input format formatte formatted forward "
     "forward-only forwards fragmen fragment fram frame frame-col frame-db frame-down frame-field frame-file frame-inde "
     "frame-index frame-line frame-name frame-row frame-spa frame-spacing frame-val frame-value frame-x frame-y frequency from "
     "from-c from-chars from-cur from-current from-p from-pixels full-height full-height-chars full-height-p full-height-pixels "
     "full-pathn full-pathname full-width full-width-chars full-width-p full-width-pixels function function-call-type gateway "
     "gateways ge generate-pbe-key generate-pbe-salt generate-random-key generate-uuid get get-attr-call-type get-attribute "
     "get-attribute-node get-binary-data get-bits get-blue get-blue-value get-browse-col get-browse-column get-buffer-handle"sv, 
     "any blob byte char date datetime decimal dict double float int int64 integer long map object option real set short size "
     "string text time void"sv, 1},
    {"OpenQASM", "openqasm", "qasm"sv, "//", "/*", "*/", "\"'", "", 
     "OPENQASM barrier c-h c-i c-x c-y c-z creg depolarizing_channel if include load_state qreg qubit qubits version"sv, "map"sv, 0},
    {"OpenSCAD", "openscad", "scad"sv, "//", "/*", "*/", "\"'", "", "PI else for function if include intersection_for module return undef use"sv, 
     "abs acos asin assign atan atan2 ceil children chr circle color concat cos cross cube cylinder difference dxf_cross "
     "dxf_dim dxf_linear_extrude echo exp floor hull import import_dxf intersection len let linear_extrude ln log lookup max "
     "min minkowski mirror multmatrix norm offset parent_module polygon polyhedron pow projection rands render resize rotate "
     "rotate_extrude round scale search sign sin sphere sqrt square str surface tan text translate union version version_num"sv, 0},
    {"OpenType Feature File", "opentype-feature-file", "fea"sv, "#", "", "", "\"'", "", 
     "Character FeatUILabelNameID FeatUITooltipTextNameID NULL ParamUILabelNameID SampleTextNameID anon anonymous cvParameters "
     "excludeDFLT feature featureNames hang icfb icft ideo idtp ignore includeDFLT lookup math name romn sizemenuname table "
     "useExtension"sv, "", 0},
    {"OverpassQL", "overpassql", "overpassql"sv, "//", "/*", "*/", "\"'", "", 
     "adiff area areas around asc bb bbox bn body br bw center changed changeset compare complete count data derived diff else "
     "for foreach geocodeArea geocodeBbox geocodeCoords geocodeId geom id ids if lat lon maxsize meta newer node nodes noids "
     "nwr otype out pivot poly qt rel relation relations retro skel style tags timeout type uid user version way ways"sv, "date timestamp"sv, 0},
    {"OverPy", "overpy", "opy"sv, "#", "", "", "\"'", "", 
     "RULE_CONDITION RULE_START attacker break case const continue def default del do elif else enum eventAbility eventDamage "
     "eventDirection eventHealing eventPlayer eventWasCriticalHit eventWasEnvironment eventWasHealthPack false for globalvar "
     "goto healee healer hostPlayer if lambda loc localPlayer macro null pass playervar return rule ruleCondition self settings "
     "signed subroutine switch true unsigned victim while"sv, "bool float int"sv, 0},
    {"Ox", "ox", "ox oxh oxo"sv, "//", "/*", "*/", "\"'", "", 
     "_Pragma break case class const continue decl default delete do else enum extern for foreach goto if import include matrix "
     "new pragma return serial static struct switch switch_single while"sv, "array char double int string"sv, 0},
    {"Oxygene", "oxygene", "oxygene"sv, "//", "/*", "*/", "\"'", "", 
     "abstract add and as asc asm aspect assembly async autoreleasepool await begin block break by case cdecl class const "
     "constructor continue copy create default delegate deprecated desc destructor dimension distinct div do downto dynamic "
     "each else empty end ensure enum equals event except exit extension external false field final finalization finalize "
     "finalizer finally flags for forward from function future global goto group has helper if implementation implements "
     "implies in index inherited initialization inline interface into invariants is iterator join lazy library lifetimestrategy "
     "locked locking loop mapped matching method mod module namespace nested new nil not notify nullable of old on operator or "
     "order otherwise out overload override packed parallel param params partial pascal pinned platform private procedure "
     "property protected public published queryable raise raises read readonly record reference register reintroduce remove "
     "repeat require required result reverse safecall sealed select selector self sequence shl shr skip soft static stdcall "
     "step strict strong take then to true try type unconstrained unmanaged unretained unsafe until uses using var virtual "
     "volatile weak where while with write xor yield"sv, "", 1},
    {"Oz", "oz", "oz"sv, "%", "", "", "\"", "", "false fun nil proc true"sv, "", 0},
    {"P4", "p4", "p4"sv, "//", "/*", "*/", "\"'", "", 
     "action action_profile actions and control counter default else extern false field_list field_list_calculation header "
     "header_type hit if latest max_size metadata meter min_size miss or packets parser parser_exception parser_value_set reads "
     "register return support_timeout table true varbit"sv, 
     "attributes bit bool bytes direct exact fields instance_count int layout length lpm mask max_length min_width range result "
     "saturating size static ternary type valid width"sv, 0},
    {"Pact", "pact", "pact"sv, ";", "", "", "\"", "", 
     "bless defcap defconst defpact defproperty defschema deftable defun false guard implements interface invariant invariants "
     "keyset let module properties property step step-with-rollback table true use value"sv, "bool decimal integer list object string time"sv, 0},
    {"Pan", "pan", "pan"sv, "#", "", "", "\"'", "", 
     "bind declaration else extensible final for foreach function if include object prefix structure template type unique valid "
     "variable while with"sv, 
     "append base64_decode base64_encode clone create debug delete deprecated digest error escape exists file_contents first "
     "format if_exists index is_boolean is_defined is_double is_list is_long is_nlist is_null is_number is_property is_resource "
     "is_string key length list match matches merge next nlist path_exists prepend replace return splice split substr "
     "to_boolean to_double to_long to_lowercase to_string to_uppercase traceback unescape value"sv, 0},
    {"Papyrus", "papyrus", "psc"sv, ";", "", "", "\"", "", 
     "as auto autoreadonly conditional else elseif endevent endfunction endif endproperty endstate endwhile event extends false "
     "function global hidden if import length native new none parent property return scriptname self state true while"sv, "bool float int string"sv, 1},
    {"Parrot", "parrot", "parrot"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Parrot Assembly", "parrot-assembly", "pasm"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Parrot Internal Representation", "parrot-internal-representation", "pir"sv, "#", "", "", "\"'", "", "", "", 0},
    {"PDDL", "pddl", "pddl"sv, ";", "", "", "\"", "", "#t and assign decrease define domain either exists forall increase maximize minimize not or problem undefined"sv, "", 0},
    {"Pep8", "pep8", "pep"sv, ";", "", "", "\"", "", "", "", 0},
    {"Pic", "pic", "pic chem"sv, "#", "", "", "\"'", "", "", "", 8},
    {"PigLatin", "piglatin", "pig"sv, "--", "/*", "*/", "\"'", "", 
     "all and arrange as asc assert bag bigdecimal biginteger by bytearray case cat cd chararray clear cogroup copyfromlocal "
     "copytolocal cp cross cube define desc describe distinct dump else end exec explain false filter foreach fs full generate "
     "group help history if illustrate import inner into join kill left limit load ls mkdir mv not null or order outer parallel "
     "pwd quit register returns right rm rmf run sample sh split stderr stdin stdout store stream then through true union using "
     "when"sv, "any boolean datetime double float int long map set tuple"sv, 1},
    {"PL/I", "pl-i", "pli pl1"sv, "", "/*", "*/", "\"'", "", 
     "activate aligned alloc allocate anycondition anydata anytype append area attention attn auto automatic b1 b2 b3 b4 "
     "backup_date backwards based batch begin bfile bin binary binary_integer block_boundary_format block_io block_size "
     "bucket_size buf buffered builtin bulk_exceptions bulk_rowcount by call cancel_control_o carriage_return_format case "
     "character check clob close col column complex cond condition conn connected constant contiguous contiguous_best_try "
     "controlled conv conversion copy cplx creation_date ctl current_position cursor data day dcl deactivate dec declare def "
     "default default_file_name deferred_write defined delay delete desc descriptor descriptors dft dictionary dim dimension "
     "direct display do dsinterval_unconstrained edit else elsif end endfile endpage entry env environment error event excl "
     "exclusive exit expiration_date ext extension_size external false fast_delete fatal fetch file file_id file_id_to "
     "file_size finish fixed fixed_control_from fixed_control_size fixed_control_size_to fixed_control_to fixed_length_records "
     "fixedoverflow fofl for forall format found from generic get globaldef globalref go goto group_protection halt hour ident "
     "if ignore ignore_line_marks in include index_number indexed inform init initial initial_fill input internal interval into "
     "irred irreducible isopen key keyed keyfrom keyto label leave like linesize lob local locate lock_on_read lock_on_write "
     "loop main manual_unlocking match_greater match_greater_equal match_next match_next_equal maximum_record_number "
     "maximum_record_size member minute mlslabel month multiblock_count multibuffer_count name natural naturaln nchar nchar_cs "
     "nclob no_echo no_filter no_share nocheck noconv noconversion nofixedoverflow nofofl nolist nolock none nonexistent_record "
     "nonrecursive nonvar nonvarying nooverflow norescan nosize nostrg nostringrange nostringsize nostrz nosubrg "
     "nosubscriptrange notfound nozdiv nozerodivide null numeric nvarchar offset ofl on open options order other otherwise "
     "output overflow owner_group owner_id owner_member owner_protection page pagesize parameter parm pending pic picture "
     "pls_int pls_integer pointer pos position positive positiven prec precision print printer_format proc procedure prompt ptr "
     "purge_type_ahead put range raw read read_ahead read_check read_regardless readonly record record_id record_id_access "
     "record_id_to recursive red reducible reentrant refer reference release reorder repeat replace reply rescan "
     "retrieval_pointers return returns revert revision_date rewind_on_close rewind_on_open rewrite rowcount rowtype sbttl "
     "scalarvarying second select seql sequential shared_read shared_write signal signtype skip smallint snap spool statement "
     "static stop storage stream strg stringrange stringsize structure strz sub subrg subscriptrange supersede sys_refcursor "
     "sysin sysprint system system_protection tab table task temporary then timeout_period timestamp_tz_unconstrained "
     "timestamp_unconstrained title to transient transmit true truncate type ufl unal unaligned unbuf unbuffered undefinedfile "
     "underflow undf union unlock until update urowid user_open val value var varchar varchar2 variable varying vaxcondition "
     "wait wait_for_record warn when while world_protection write write_behind write_check year yminterval_unconstrained zdiv "
     "zerodivide zone"sv, 
     "any bit blob boolean byte char date decimal double float int integer list long number optional real set size string time "
     "timestamp"sv, 1},
    {"PlantUML", "plantuml", "puml iuml plantuml"sv, "'", "", "", "\"", "", 
     "@end @start abstract as caption class down else end enum footer header height hide hnote if is left legend max note of on "
     "over ref remove repeat right rnote scale show skinparam then title up while width"sv, "", 9},
    {"PogoScript", "pogoscript", "pogo"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"Polar", "polar", "polar"sv, "#", "", "", "\"'", "", "assert assert_not false fixture if iff setup test true type"sv, "", 0},
    {"Portugol", "portugol", "por"sv, "//", "/*", "*/", "\"'", "", 
     "NULL biblioteca cadeia caractere caso continue cos default div enquanto enum escolha escreva falso in inclua inteiro leia "
     "logico mod nova novo ou out para parent programa raiz se sen senao state struct super this variavel verdadeiro"sv, "array funcao optional real"sv, 0},
    {"PostCSS", "postcss", "pcss postcss"sv, "//", "/*", "*/", "\"'", "", 
     "@function @include @mixin Hz ch cm deg dpcm dpi dppx em ex grad in kHz mm ms pc pt px rad rem turn vh vmax vmin vw"sv, "", 0},
    {"Power Query", "power-query", "pq"sv, "//", "/*", "*/", "\"'", "", 
     "#infinity #nan #sections #shared action and anynonnull as binary datetimezone duration each else error false function if "
     "in is let logical meta none not null nullable or otherwise record section shared table then true try type"sv, "any date datetime list number optional text"sv, 0},
    {"PowerBuilder", "powerbuilder", "sra sru srw"sv, "//", "/*", "*/", "\"'", "", 
     "_debug alias and autoinstantiate call case catch choose close commit connect constant continue create current cursor "
     "declare delete describe descriptor destroy disconnect do dynamic else elseif end enumerated event execute exit external "
     "false fetch finally first for forward from function global goto halt if immediate indirect insert into intrinsic is last "
     "library loop namespace native next not null of on open or parent post prepare prior private privateread privatewrite "
     "procedure protected protectedread protectedwrite prototypes public readonly ref release return rollback rpcfunc select "
     "selectblob shared sqlca static step subroutine super system systemread systemwrite then this throw throws to trigger true "
     "try type until update updateblob using values variables where while with within xor"sv, 
     "any blob boolean byte char character date datetime dec decimal double int integer long longlong longptr real set string "
     "time uint ulong unsignedinteger unsignedlong"sv, 1},
    {"Praat", "praat", "praat"sv, "#", "", "", "\"'", "", 
     "assert call clearinfo demo editor elif else elsif endeditor endfor endform endif endproc endwhile fi for from if minus "
     "nocheck noprogress nowarn plus procedure repeat select stopwatch then to until while"sv, "dx dy ncol nrow nx ny xmax xmin ymax ymin"sv, 0},
    {"Proguard", "proguard", "", "#", "", "", "\"'", "", 
     "-assumenosideeffects -dontnote -dontobfuscate -dontoptimize -dontshrink -dontwarn -keep -keepattributes "
     "-keepclasseswithmembers -keepclassmembers -keepnames class enum extends final implements interface private protected "
     "public static"sv, "", 0},
    {"Promela", "promela", "pml"sv, "//", "/*", "*/", "\"'", "", 
     "D_proctype active atomic break c_code c_decl c_expr c_state c_track chan d_step do fi for goto hidden if in init inline "
     "local ltl mtype never notrace od priority proctype provided select show skip trace typedef unless xr xs"sv, "NULL STDIN _ _last _nr_pr _pid _priority bit bool byte else false int np_ nullptr pid short true unsigned"sv, 0},
    {"Propeller Spin", "propeller-spin", "spin"sv, "'", "", "", "\"", "", 
     "ABORT Abort CLKFREQ CNT CON ClkFreq Cnt Con DAT Dat FROM From NEXT Next OBJ Obj P8X32A P8X32a P8x32a PRI PUB Pri Pub QUIT "
     "Quit RETURN Return TO To UNTIL Until VAR Var WHILE While _CLKMODE _Clkmode _XINFREQ _Xinfreq _clkMode _clkmode _xinFreq "
     "_xinfreq abort and class clkFreq clkfreq cls cnt con dat def else elseif from global if import in is lambda next not obj "
     "or p8x32a pri pub quit repeat return self to until var while"sv, "BYTE Byte KeyboardInterrupt Long NotImplemented RES Res StopIteration WORD Word byte long word"sv, 0},
    {"Protocol Buffer Text Format", "protocol-buffer-text-format", "textproto pbt pbtxt txtpb"sv, "#", "", "", "\"'", "", "Infinity NaN false null true"sv, "", 0},
    {"Pug", "pug", "jade pug"sv, "//-", "", "", "\"'", "", "", "", 8},
    {"PureBasic", "purebasic", "pb pbi"sv, ";", "", "", "\"", "", 
     "Align And As Break CallDebugger Case CompilerCase CompilerDefault CompilerElse CompilerElseIf CompilerEndIf "
     "CompilerEndSelect CompilerError CompilerIf CompilerSelect CompilerWarning Continue Data DataSection Debug DebugLevel "
     "Declare DeclareC DeclareCDLL DeclareDLL DeclareModule Default Define Dim DisableASM DisableDebugger DisableExplicit Else "
     "ElseIf EnableASM EnableDebugger EnableExplicit End EndDataSection EndDeclareModule EndEnumeration EndIf EndImport "
     "EndInterface EndMacro EndModule EndProcedure EndSelect EndStructure EndStructureUnion EndWith Enumeration "
     "EnumerationBinary Extends FakeReturn For ForEach ForEver Global Gosub Goto If Import ImportC IncludeBinary IncludeFile "
     "IncludePath Interface Macro MacroExpandedCount Module NewList NewMap Next Not Or Procedure ProcedureC ProcedureCDLL "
     "ProcedureDLL ProcedureReturn Protected Prototype PrototypeC ReDim Read Repeat Restore Return Runtime Select Shared Static "
     "Step Structure StructureUnion Swap Threaded To UndefineMacro Until UnuseModule UseModule Wend While With XIncludeFile XOr"sv, "", 0},
    {"Pyret", "pyret", "arr"sv, "#", "", "", "\"'", "", 
     "and as ascending ask block by cases check data deriving descending do does-not-raise else end examples extend extract "
     "false for from fun hiding if import include is is-not lam lazy let letrec load method module newtype of or provide raises "
     "reactor rec ref sanitize satisfies select shadow sharing sieve spy table then transform true type use using var when "
     "where with"sv, "", 0},
    {"q", "q", "q"sv, "/", "", "", "\"'", "", 
     "abs acos aj aj0 ajf ajf0 all and asc asin asof atan attr avg avgs bin binr by ceiling cols cor cos count cov cross csv "
     "cut delete deltas desc dev differ distinct div do dsave each ej ema enlist eval except exec exit exp fby fills first "
     "fkeys flip floor from get getenv group gtime hclose hcount hdel hopen hsym iasc idesc if ij ijf in insert inter inv key "
     "keys last like lj ljf load log lower lsq ltime ltrim mavg max maxs mcount md5 mdev med meta min mins mmax mmin mmu mod "
     "msum neg next not null or over parse peach pj prd prds prev prior rand rank ratios raze read0 read1 reciprocal reval "
     "reverse rload rotate rsave rtrim save scan scov sdev select setenv show signum sin sqrt ss ssr sublist sum sums sv svar "
     "system tables tan til trim type uj ujf ungroup union update upper upsert value var view views vs wavg where while within "
     "wj wj1 wsum ww xasc xbar xcol xcols xdesc xexp xgroup xkey xlog xprev xrank"sv, "any int set string"sv, 2},
    {"Q#", "qsharp", "qs"sv, "//", "/*", "*/", "\"'", "", 
     "Adj Adjoint Controlled Ctl One Pauli PauliI PauliX PauliY PauliZ Qubit Range Result Zero and apply as auto body borrow "
     "borrowing break continue distribute elif else export fail false fixup for function if import in internal intrinsic invert "
     "is let mutable namespace new newtype not open operation or parallel repeat return self struct true until use using while "
     "within"sv, "Add BigInt Bool Div Double Eq Exp Int Integral Iterable Mod Mul Ord Show Signed String Sub Unit set size"sv, 0},
    {"QMake", "qmake", "pro pri"sv, "#", "", "", "\"'", "", 
     "CONFIG DEFINES DEF_FILE DEPENDPATH DESTDIR DESTDIR_TARGET DISTFILES DLLDESTDIR DSP_TEMPLATE FORMS HEADERS INCLUDEPATH "
     "LEXIMPLS LEXOBJECTS LEXSOURCES LIBS MAKEFILE MAKEFILE_GENERATOR MAKE_MAKEFILE MOC_DIR OBJECTS OBJECTS_DIR OBJMOC "
     "POST_TARGETDEPS PRECOMPILED_HEADER PRE_TARGETDEPS QMAKE QMAKESPEC QMAKE_APP_FLAG QMAKE_APP_OR_DLL QMAKE_AR_CMD "
     "QMAKE_CFLAGS_DEBUG QMAKE_CFLAGS_MT QMAKE_CFLAGS_MT_DBG QMAKE_CFLAGS_MT_DLL QMAKE_CFLAGS_MT_DLLDBG QMAKE_CFLAGS_RELEASE "
     "QMAKE_CFLAGS_SHLIB QMAKE_CFLAGS_THREAD QMAKE_CFLAGS_WARN_OFF QMAKE_CFLAGS_WARN_ON QMAKE_CLEAN QMAKE_CXXFLAGS_DEBUG "
     "QMAKE_CXXFLAGS_MT QMAKE_CXXFLAGS_MT_DBG QMAKE_CXXFLAGS_MT_DLL QMAKE_CXXFLAGS_MT_DLLDBG QMAKE_CXXFLAGS_RELEASE "
     "QMAKE_CXXFLAGS_SHLIB QMAKE_CXXFLAGS_THREAD QMAKE_CXXFLAGS_WARN_OFF QMAKE_CXXFLAGS_WARN_ON QMAKE_EXTENSION_SHLIB "
     "QMAKE_EXT_CPP QMAKE_EXT_H QMAKE_EXT_LEX QMAKE_EXT_MOC QMAKE_EXT_OBJ QMAKE_EXT_PRL QMAKE_EXT_UI QMAKE_EXT_YACC "
     "QMAKE_FAILED_REQUIREMENTS QMAKE_FILETAGS QMAKE_INCDIR QMAKE_INCDIR_OPENGL QMAKE_INCDIR_QT QMAKE_INCDIR_THREAD "
     "QMAKE_INCDIR_X QMAKE_INFO_PLIST QMAKE_LFLAGS QMAKE_LFLAGS_CONSOLE QMAKE_LFLAGS_CONSOLE_DLL QMAKE_LFLAGS_DEBUG "
     "QMAKE_LFLAGS_PLUGIN QMAKE_LFLAGS_QT_DLL QMAKE_LFLAGS_RELEASE QMAKE_LFLAGS_SHAPP QMAKE_LFLAGS_SHLIB QMAKE_LFLAGS_SONAME "
     "QMAKE_LFLAGS_THREAD QMAKE_LFLAGS_WINDOWS QMAKE_LFLAGS_WINDOWS_DLL QMAKE_LIBDIR QMAKE_LIBDIR_FLAGS QMAKE_LIBDIR_OPENGL "
     "QMAKE_LIBDIR_QT QMAKE_LIBDIR_X QMAKE_LIBS QMAKE_LIBS_CONSOLE QMAKE_LIBS_OPENGL QMAKE_LIBS_OPENGL_QT QMAKE_LIBS_QT "
     "QMAKE_LIBS_QT_DLL QMAKE_LIBS_QT_OPENGL QMAKE_LIBS_RT QMAKE_LIBS_RTMT QMAKE_LIBS_THREAD QMAKE_LIBS_WINDOWS QMAKE_LIBS_X "
     "QMAKE_LIB_FLAG QMAKE_LINK_SHLIB_CMD QMAKE_LN_SHLIB QMAKE_MOC_SRC QMAKE_POST_LINK QMAKE_PRE_LINK QMAKE_QMAKE QMAKE_QT_DLL "
     "QMAKE_RUN_CC QMAKE_RUN_CC_IMP QMAKE_RUN_CXX QMAKE_RUN_CXX_IMP QMAKE_TARGET QMAKE_UIC QT QT_THREAD RCC_DIR RC_FILE "
     "REQUIRES RES_FILE SOURCES SRCMOC SUBDIRS TARGET TARGET_EXT TEMPLATE TRANSLATIONS UICIMPLS UICOBJECTS UI_DIR "
     "UI_HEADERS_DIR UI_SOURCES_DIR VERSION VER_MAJ VER_MIN VER_PAT VPATH YACCIMPLS YACCOBJECTS YACCSOURCES app app_bundle "
     "console core debug designer dll exceptions flat gui lib mac network no_batch no_lflags_merge opengl plugin ppc qt "
     "qt3support qtestlib release rtti sql staticlib stl subdirs svg thread uic3 unix vcapp vclib warn_off warn_on win32 "
     "windows x11 x86 xml"sv, "", 0},
    {"QuakeC", "quakec", "qc"sv, "//", "/*", "*/", "\"'", "", 
     "$base $cd $frame $origin $scale $skin __variant __wrap break case class const continue default do else entity enum for "
     "goto if local new return static struct switch typedef union vector while"sv, "float int string void"sv, 0},
    {"Quint", "quint", "qnt"sv, "//", "/*", "*/", "\"'", "", 
     "action all and as assume const def else export false from if iff implies import invariant leadsTo match module nondet not "
     "observation or pure run strongFair temporal true type val var weakFair"sv, "Bool Int List Map Nat Rec Set Tup any bool int str"sv, 0},
    {"Ragel", "ragel", "rl"sv, "%", "", "", "\"", "", 
     "access action alnum alpha alphtype any ascii cntrl digit empty extend getkey graph include lower machine print punct "
     "space upper write xdigit zlen"sv, "", 0},
    {"RAScript", "rascript", "rascript"sv, "//", "/*", "*/", "\"'", "", "#ID #MinimumVersion class else false for function if in return this true"sv, "", 0},
    {"RBS", "rbs", "rbs"sv, "#", "", "", "\"'", "", 
     "alias as attr_accessor attr_reader attr_writer bot class def end extend in include instance interface module nil out "
     "prepend private public self singleton top type unchecked untyped use"sv, "bool void"sv, 0},
    {"REALbasic", "realbasic", "rbbas rbfrm rbmnu rbres rbtbar rbuistate"sv, "'", "", "", "\"", "", 
     "addhandler addressof aggregate alias and andalso ansi as ascending assembly async auto await byref byval call case catch "
     "cbool cbyte cchar cdate cdbl cdec cint class clng cobj compare const continue cshort csng cstr ctype custom declare "
     "default delegate descending dim directcast distinct do each else elseif end endif enum equals erase error event exit "
     "false finally for friend from function get gettype global gosub goto group handles if implements imports in inherits "
     "interface into is isnot iterator join key let lib like loop me mod module mustinherit mustoverride mybase myclass nameof "
     "namespace narrowing new next not notinheritable notoverridable of on operator or orelse out overloads overridable "
     "overrides paramarray partial preserve private property protected public raiseevent readonly redim region removehandler "
     "resume return select shadows shared single skip static step stop structure sub synclock take then throw to true try "
     "trycast typeof unicode until using variant wend when where while widening with withevents writeonly xor yield"sv, "boolean byte char date decimal double integer long nothing object option optional set short string"sv, 1},
    {"ReasonLIGO", "reasonligo", "religo"sv, "//", "/*", "*/", "\"'", "", "assert else failwith if let rec switch"sv, "type"sv, 0},
    {"Rebol", "rebol", "reb r2 r3 rebol"sv, ";", "", "", "\"", "", 
     "append at back break context does exit func funct function halt has head insert next quit repend return routine tail"sv, "as to"sv, 0},
    {"Red", "red", "red reds"sv, ";", "", "", "\"", "", 
     "append at back break context does exit func funct function halt has head insert next quit repend return routine tail"sv, "as as-byte as-float as-integer to"sv, 0},
    {"Redcode", "redcode", "cw"sv, ";", "", "", "\"", "", "", "", 0},
    {"Regular Expression", "regular-expression", "regexp regex"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"REXX", "rexx", "rexx pprx rex"sv, "", "/*", "*/", "\"'", "", 
     "address arg by call do drop else end exit for forever if interpret iterate leave nop numeric off on options parse pull "
     "push queue return say select signal then to trace until while"sv, "", 1},
    {"Rhai", "rhai", "rhai"sv, "//", "/*", "*/", "\"'", "", 
     "as async await break case catch const continue default do else exit export false fn for global go goto if import in let "
     "loop match module new nil null package private protected public return shared spawn static super switch sync this thread "
     "throw true try until use var while with yield"sv, "void"sv, 0},
    {"Ring", "ring", "ring"sv, "#", "", "", "\"'", "", 
     "AGAIN AND Again And BREAK BUT BYE Break But Bye CALL CATCH CLASS Call Catch Class DO DONE Do Done ELSE END EXIT Else End "
     "Exit FALSE FOR FROM FUNC False For From Func GIVE Give IF IMPORT IN If Import In LOAD LOOP Load Loop NEW NEXT NOT New "
     "Next Not OFF OK ON OR OTHER Off Ok On Or Other PACKAGE PRIVATE Package Private RETURN Return SEE STEP SWITCH See Step "
     "Switch TO TRUE TRY To True Try WHILE While again and break but bye call catch class do done else end exit false for from "
     "func give if import in load loop new next not off ok on or other package private return see step switch to true try while"sv, "", 0},
    {"RobotFramework", "robotframework", "robot resource"sv, "#", "", "", "\"'", "", "AND BREAK CONTINUE ELSE END EXCEPT FINALLY FOR GIVEN IF IN RETURN TRY VAR WHILE"sv, "", 8},
    {"Rocq Prover", "rocq-prover", "coq"sv, "", "(*", "*)", "\"", "", 
     "Abort Admitted All Arguments Axiom Axioms Bind Canonical Check Class Close CoFixpoint CoInductive Coercion Compute "
     "Context Contextual Corollary Declare Defined Definition Delimit Elpi End Equations Equations? Eval Example Existing "
     "Export Extract Fact Fail Fixpoint From Function Global Goal Graph Hint Hypotheses Hypothesis Implicit Implicits Import "
     "Include Inductive Instance Lemma Let Local Ltac Ltac2 Module Monomorphic Morphism Notation Number Opaque Open Parameter "
     "Parameters Polymorphic Prenex Print Printing Program Projections Proof Property Proposition Qed Record Relation Remark "
     "Require Reserved Resolve Restart Rewrite Save Scheme Scope Search Section Set Show Strict String Structure Tactic Theorem "
     "Transparent Types Undo Universe Unset Unshelve Variable Variables Variant View abstract admit after apply as assert "
     "assumption auto autorewrite bool_congr by case cbv change clear cofix compute congr congruence constructor contradiction "
     "cut cutrewrite destruct discriminate do done eapply eauto econstructor elim else end erewrite etransitivity exact exists "
     "exists2 field first fix fold for forall fun generalize have hnf idtac if in induction injection inside intro intros "
     "intuition inversion is last lazy left let lia loss lra mapping match move nat_congr nat_norm native_compute nia nosimpl "
     "now nra of omega outside pattern pose psatz red refine reflexivity rename repeat replace return revert rewrite right ring "
     "romega set setoid_rewrite simpl solve split struct subst suff suffices symmetry tauto then transitivity trivial try "
     "unfold unlock using via vm_compute warning with without wlog"sv, "Prop SProp Type false true"sv, 0},
    {"ROS Interface", "ros-interface", "action srv"sv, "#", "", "", "\"'", "", "@optional duration false true wstring"sv, "bool byte char float32 float64 int16 int32 int64 int8 string time uint16 uint32 uint64 uint8"sv, 0},
    {"Rouge", "rouge", "rg"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"RouterOS Script", "routeros-script", "rsc"sv, "#", "", "", "\"'", "", 
     "add and as-value delay disable do else enable error export false find for foreach from get global if import in local no "
     "nothing on-error or parse pick print put remove resolve return set step time to toarray tonum tostr true while yes"sv, "", 0},
    {"RPGLE", "rpgle", "rpgle sqlrpgle"sv, "//", "", "", "\"'", "", 
     "absent according acctng acq action activate add adddur alias all alloc allocate allow alter an and andeq andge andgt "
     "andle andlt andne append applname array_agg array_trim as asc asensitive assert-f assert-t associate at atomic attach "
     "attributes authorization autonomous before begin begsr between binary bind bitoff biton bson bufferpool by cab cabeq "
     "cabge cabgt cable cablt cabne cache call callb called callp cardinality cas case caseq casge casgt casle caslt casne cast "
     "cat ccsid chain character check checkr cl clear client_host client_ipaddr client_port clob close cluster collect "
     "collection column comment commit comp compact comparisons compeq compge compgt comple complt compne compress concat "
     "concurrent condition connect connect_by_root connection constant constraint contains content continue copy count "
     "count_big create createin cross ctl-opt cube cume_dist current current_date current_path current_schema current_server "
     "current_time current_timestamp current_timezone current_user cursor cycle data data-gen data-into database datalink "
     "datapartitionname datapartitionnum day days db2general db2genrl db2sql dbclob dbinfo dbpartitionname dbpartitionnum dcl-c "
     "dcl-ds dcl-enum dcl-f dcl-parm dcl-pi dcl-pr dcl-proc dcl-s dcl-subf deactivate dealloc deallocate dec decfloat declare "
     "default defaults defer define defined definition del delete deleting dense_rank denserank desc describe descriptor detach "
     "detail deterministic diagnostics disable disallow disconnect disk distinct div do document dou doueq douge dougt doule "
     "doult doune dow doweq dowge dowgt dowle dowlt downe downto drop ds dsply dump dynamic each else elseif empty enable "
     "encoding encryption end end-ds end-enum end-pi end-pr end-proc endcs enddo endfor endif ending endmon endsl endsr "
     "enforced error escape eval eval-corr evalr every except exception excluding exclusive exec execute exfmt exists exit exsr "
     "extend external extract extrct false fenced feod fetch fieldproc file final first_value for for-each force foreign foreq "
     "forge forgt forle forlt format forne found free freepage from full function gbpcache general generated get global go goto "
     "grant graphic group handler hash hash_row hashed_value having hint hold hour hours id identity if ifeq ifge ifgt ifle "
     "iflt ifne ignore immediate implicitly in include including inclusive increment index indexbp indicator inf infinity "
     "inherit inline inner inout insensitive insert inserting integrity interpret intersect into is isnull isolation iter "
     "iterate java job_name join json_array json_arrayagg json_exists json_object json_objectagg json_query json_table "
     "json_value keep key keys kfld klist label lag language large last_value lateral lead leave leavesr left level2 like limit "
     "linktype listagg local localdate localtime localtimestamp location locator lock locksize log logged lookup loop lr "
     "maintained mask matched materialized maxvalue merge mhhzo mhlzo microsecond microseconds minpctused minute minutes "
     "minvalue mirror mixed mlhzo mllzo mode modifies monitor month months move movea movel mr mult mvr namespace nan national "
     "natural nchar nclob nested new new_table next nextval no nocache nocycle nodename nodenumber nodetail nomaxvalue "
     "nominvalue none noorder normalized not notnull nth_value ntile null nulls numeric nvarchar obid occur of off offset old "
     "old_table omit on on-error on-excp on-exit only open optimize or order ordinality oreq organize orge orgt orle orlt orne "
     "other out outer ov over overlay overriding package package_name package_schema package_version padded page pagesize "
     "parameter parm part partition partitioned partitioning partitions passing password path pctfree percent_rank "
     "percentile_cont percentile_disc period permission pi piecesize pipe plan plist position post pr precision prepare prevval "
     "primary printer prior priqty privileges procedure process_id program programid query range rank ratio_to_report rcdfmt "
     "read readc reade readp readpe reads realloc recovery references referencing refresh regexp_like rel release rename repeat "
     "reset resignal restart restrict result result_set_locator return returning returns revoke rid right rolbk rollback rollup "
     "routine routine_schema routine_specific_name routine_type row row_number rowid rownumber rows rrn rt run savepoint sbcs "
     "scalar scan schema scratchpad scroll search second seconds secqty secured select sensitive seq sequence "
     "server_mode_job_name session session_user setgt setll setoff seton shtdn signal simple skip smallint snan snd-msg some "
     "sorta source special specific sql sqlcod sqlcode sqler1 sqler2 sqler3 sqler4 sqler5 sqler6 sqlerl sqlerm sqlerp sqlerr "
     "sqlerrd sqlerrmc sqlerrml sqlerror sqlerrp sqlid sqlind_default sqlind_unassigned sqlstate sqlstt sqlwarn sqlwarning "
     "sqlwn0 sqlwn1 sqlwn2 sqlwn3 sqlwn4 sqlwn5 sqlwn6 sqlwn7 sqlwn8 sqlwn9 sqlwna sqlwrn sqrt sr stacked start starting "
     "statement static stdcharsize stogroup sub subdur subst substring summary synonym system_time system_user table tablespace "
     "tablespaces tag test testb testn testz then thread_id threadsafe to transaction transfer trigger trim trim_array true "
     "truncate try_cast type udate uday umonth undefined undo union unique unlock unnest until update updating uri usage use "
     "user userid using uyear value values varbinary varchar vargraphic variable variant varying vcat version versioning view"sv, 
     "any array bigint bit blob boolean char date decimal double float int integer json long object option real set time "
     "timestamp unit unknown"sv, 1},
    {"Sail", "sail", "sail"sv, "//", "/*", "*/", "\"'", "", 
     "$include bitfield clause dec default effect else enum for forall foreach function if in infix let match operator order "
     "overload register return scattered then type union val var vector while"sv, "atom int"sv, 0},
    {"SAS", "sas", "sas"sv, "", "/*", "*/", "\"'", "", 
     "_all_ _automatic_ _character_ _infile_ _n_ _name_ _null_ _numeric_ _user_ _webout_ abort add alter and array as attrib by "
     "call cards cards4 cascade catname check continue create data datalines datalines4 delete delim delimiter describe display "
     "distinct dm do drop else end endsas error file filename footnote foreign format from goto group having if in index infile "
     "informat input insert into keep key label leave length libname like link list lostcard merge message missing modify "
     "msgtype not null on options or order out output page primary put quit redirect references remove rename replace reset "
     "restrict retain return run select set skip startsas stop systask table then title unique until update validate view "
     "waitsas where while window x"sv, 
     "abs addr airy arcos arsin atan attrc attrn band betainv blshift bnot bor bquote brshift bxor byte cdf ceil cexist cinv "
     "close cmpres cnonct collate compbl compound compress compstor cos cosh css curobs cv daccdb daccdbsl daccsl daccsyd "
     "dacctab dairy datatyp date datejul datepart datetime day dclose depdb depdbsl depsl depsyd deptab dequote dhms dif "
     "digamma dim dinfo dnum dopen doptname doptnum dread dropnote dsname erf erfc eval exist exp fappend fclose fcol fdelete "
     "fetch fetchobs fexist fget fileexist fileref finfo finv fipname fipnamel fipstate floor fnonct fnote fopen foptname "
     "foptnum fpoint fpos fput fread frewind frlen fsep fuzz fwrite gaminv gamma getoption getvarc getvarn global hbound hms "
     "hosthelp hour ibessel indexc indexw inputc inputn int intck intnx intrr irr jbessel juldate keydef kurtosis lag lbound "
     "left let lgamma libref local log log10 log2 logpdf logpmf logsdf lowcase macro max mdy mean mend min minute mod month "
     "mopen mort n netpv nmiss normal note npv nrbquote nrquote nrstr open ordinal pathname pdf peek peekc pmf point poisson "
     "poke probbeta probbnml probchi probf probgam probhypr probit probnegb probnorm probt putc putn qcmpres qleft qlowcase "
     "qscan qsubstr qsysfunc qtr qtrim quote qupcase ranbin rancau ranexp rangam range rank rannor ranpoi rantbl rantri ranuni "
     "repeat resolve reverse rewind right round saving scan sdf second sign sin sinh skewness soundex spedis sqrt std stderr "
     "stfips stname stnamel str substr sum superq symget syscall sysevalf sysexec sysfunc sysget syslput sysmsg sysprod sysrc "
     "sysrput system tan tanh time timepart tinv tnonct to today translate tranwrd trigamma trim trimn trunc uniform unquote "
     "upcase uss var varfmt varinfmt varlabel varlen varname varnum varray varrayx vartype verify vformat vformatd vformatdx "
     "vformatn vformatnx vformatw vformatwx vformatx vinarray vinarrayx vinformat vinformatd vinformatdx vinformatn vinformatnx "
     "vinformatw vinformatwx vinformatx vlabel vlabelx vlength vlengthx vname vnamex vtype vtypex weekday year yyq zipfips "
     "zipname zipnamel zipstate"sv, 1},
    {"Scaml", "scaml", "scaml"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Scenic", "scenic", "scenic"sv, "#", "", "", "\"'", "", 
     "BR BUG Br Ellipsis FIXME FR False HACK NOTE None NotImplemented RB RF TODO True XXX additive async class cls def dynamic "
     "ego everywhere final from import lambda monitor new nowhere override param rB require return self with workspace"sv, "metaclass"sv, 0},
    {"Scilab", "scilab", "sci sce"sv, "//", "/*", "*/", "\"'", "", 
     "__FILE__ __LINE__ break case catch classdef continue do else elseif end end_try_catch end_unwind_protect endclassdef "
     "endevents endfor endfunction endif endmethods endproperties endswitch endwhile events for function get global if methods "
     "otherwise persistent properties return set static switch try until unwind_protect unwind_protect_cleanup while"sv, 
     "Calendar ClipBoard DominationRank G_make IsAScalar Matplot Matplot1 NDcost OS_Version PlaySound PlotSparse ReadHBSparse "
     "TCL_CreateSlave TCL_DeleteInterp TCL_DoOneEvent TCL_EvalFile TCL_EvalStr TCL_ExistArray TCL_ExistInterp TCL_ExistVar "
     "TCL_GetVar TCL_GetVersion TCL_SetVar TCL_UnsetVar TCL_UpVar _ _code2str _d _str2code abcd abinv abort about abs "
     "accept_func_default accept_func_vfsa acf acos acosd acosh acoshm acosm acot acotd acoth acsc acscd acsch "
     "addModulePreferences add_demo add_help_chapter add_module_help_chapter add_param add_profiling addcolor addf addhistory "
     "addinter addlocalizationdomain adj2sp aff2ab amell ana_style analpf analyze and aplat apropos argn arhnk arl2 arl2_ius "
     "arma2p arma2ss armac armax armax1 arobasestring2strings arsimul ascii ascii2string asciimat asec asecd asech asin asind "
     "asinh asinhm asinm assert_checkalmostequal assert_checkequal assert_checkerror assert_checkfalse assert_checkfilesequal "
     "assert_checktrue assert_comparecomplex assert_computedigits assert_cond2reltol assert_cond2reqdigits assert_generror atan "
     "atand atanh atanhm atanm atomsAutoload atomsAutoloadAdd atomsAutoloadDel atomsAutoloadList atomsCategoryList "
     "atomsCheckModule atomsDepTreeShow atomsGetConfig atomsGetInstalled atomsGetInstalledPath atomsGetLoaded "
     "atomsGetLoadedPath atomsInstall atomsIsInstalled atomsIsLoaded atomsList atomsLoad atomsQuit atomsRemove "
     "atomsRepositoryAdd atomsRepositoryDel atomsRepositoryList atomsRestoreConfig atomsSaveConfig atomsSearch atomsSetConfig "
     "atomsShow atomsSystemInit atomsSystemUpdate atomsTest atomsUpdate atomsVersion augment auread auwrite backslash balanc "
     "balreal banner base2dec basename bdiag beep bench_run besselh besseli besselj besselk bessely beta bezout bfinit bilin "
     "bilt bin2dec binomial bitand bitcmp bitget bitor bitset bitxor black blanks blkfc1i blkslvi bloc2exp bloc2ss "
     "block_parameter_error bode bode_asymp bool2s browsehistory browsevar bsplin3val bstap buildDoc buildouttb buttmag bvode "
     "bvodeS bytecode bytecodewalk c_link cainv calendar calerf calfrq call callblk canon captions casc cat cat_code "
     "cb_m2sci_gui ccontrg cd cdfbet cdfbin cdfchi cdfchn cdff cdffnc cdfgam cdfnbn cdfnor cdfpoi cdft ceil cell cell2mat "
     "cellstr center cepstrum cfspec champ champ1 char chart chdir cheb1mag cheb2mag check_gateways check_modules_xml "
     "check_versions chepol chfact chol chsolve classmarkov clc clean clean_help clear clearfun clearglobal clock closeEditor "
     "closeEditvar closeXcos cls2dls cmb_lin cmndred cmoment code2str coding_ga_binary coding_ga_identity coeff coff coffg "
     "colcomp colcompr colinout color colregul comp companion completion complex compute_initial_temp cond cond2sp condestsp "
     "configure_msifort configure_msvc conj conjgrad cont_frm cont_mat contour2di contr contrss conv conv2 convert_to_float "
     "convertindex convol convol2d convstr copfac copy copyfile corr correl cos cosd coserror cosh coshm cosm cotd cotg coth "
     "cothm cov covar createXConfiguration createdir createfun createstruct cross crossover_ga_binary crossover_ga_default csc "
     "cscd csch csgn cshep2d csim cspect csvDefault csvIsnum csvRead csvStringToDouble csvTextScan csvWrite ctr_gram ctree2 "
     "ctree3 ctree4 cumprod cumsum curblock curblockc czt dae daeoptions damp daskr dasrt dassl data2sig datafit datatipCreate "
     "datatipManagerMode datatipMove datatipRemove datatipSetDisplay datatipSetInterp datatipSetOrientation datatipSetStyle "
     "datatipToggle date datenum datevec dawson dbphi dcf dct ddp debug dec2base dec2bin dec2hex dec2oct deff definedfields "
     "degree del_help_chapter del_module_help_chapter delbpt delete deletefile delip delmenu demo_begin demo_choose "
     "demo_compiler demo_end demo_file_choice demo_folder_choice demo_function_choice demo_gui demo_run demo_viewCode denom "
     "derivat derivative des2ss des2tf det detectmsifort64tools detectmsvc64tools determ detr detrend devtools_run_builder "
     "dgettext dhinf dhnorm diag diary diff diffobjs diophant dir dirname disp dispbpt dispfiles displayhistory "
     "disposefftwlibrary dlgamma dllinfo dnaupd dneupd double drawaxis drawlater drawnow driver dsaupd dscr dsearch dseupd "
     "dsimul dst dt_ility dtsi duplicate edit edit_error editor editvar eigenmarkov eigs ell1mag emptystr end_scicosim "
     "enlarge_shape entropy eomday epred eqfir eqiir equil equil1 ereduc erf erfc erfcx erfi erfinv errcatch errclear error "
     "etime eval eval_cshep2d evans evstr example_run exec execstr exists exit exp expm exportUI export_to_hdf5 expression2code "
     "extract_help_examples eye factor factorial factors fadj2sp faurre fec feval ffilt fft fft2 fftshift fftw fftw_flags "
     "fftw_forget_wisdom fftwlibraryisloaded fieldnames figure file filebrowser fileext fileinfo fileparts filesep filt_sinc "
     "filter find findABCD findAC findBD findBDK"sv, 0},
    {"sed", "sed", "sed"sv, "#", "", "", "\"'", "", "D F G H N P Q d g h l n p q x z"sv, "", 0},
    {"Self", "self", "self"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"SELinux Policy", "selinux-policy", "te /file_contexts /genfs_contexts /initial_sids /port_contexts /security_classes"sv, "#", "", "", "\"'", "", 
     "alias allow and attribute attribute_role auditallow auditdeny category cfalse class clone common constrain ctrue "
     "default_range default_role default_type default_user dom domby dominance dontaudit else equals false filename filesystem "
     "fs_use_task fs_use_trans fs_use_xattr fscon genfscon h1 h2 high identifier if incomp inherits iomemcon ioportcon "
     "ipv4_addr ipv6_addr l1 l2 level low low_high mlsconstrain mlsvalidatetrans module netifcon neverallow nodecon not "
     "notequal object_r or path pcidevicecon permissive pirqcon policycap portcon r1 r2 r3 range range_transition require role "
     "role_transition roleattribute roles sameuser sensitivity sid source t1 t2 t3 target true type type_change type_member "
     "type_transition typealias typeattribute typebounds types u1 u2 u3 user validatetrans version_identifier xor"sv, "bool number optional"sv, 0},
    {"Shen", "shen", "shen"sv, "\\\\", "", "", "\"'", "", 
     "and cases cond datatype defcc define defmacro defprolog defun do freeze if lambda let or package trap-error where"sv, "", 0},
    {"Singularity", "singularity", "/Singularity"sv, "#", "", "", "\"'", "", 
     "appenv appfiles apphelp appinstall applabels apprun arguments as bootstrap case continue declare do done elif else "
     "environment esac export fi files for from help if in include labels local mirrorurl namespace osversion post readonly "
     "registry return runscript select setup stage startscript test then typeset until while"sv, "", 8},
    {"SIP", "sip", "sip"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"Skip", "skip", "sk"sv, "//", "/*", "*/", "\"'", "", 
     "Base Class Concrete ThisClass alias alloc allow_tracked_call always_inline as async await base break catch children class "
     "const continue cpp_export cpp_extern cpp_runtime cpp_virtual debug default deferred disasm do else end env export extends "
     "extension false final for forEachField forEachFunction freeze from frozen fun gc if in inspect inst intrinsic is log loop "
     "macro match may_alloc module mutable native no_alloc no_gc no_inline no_return no_throw nonNullable overridable private "
     "protected readonly return show static synonym test this thisClassName throw trait true try type unsafe_chill_trust_me "
     "untracked uses value wasm_export while with yield"sv, "Array Bool Char Float Int Iterator List Map Option Sequence Set String Vector void"sv, 0},
    {"Slang", "slang", "slang"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"Slash", "slash", "sl"sv, "//", "/*", "*/", "\"'", "", 
     "and catch class def else elsif extends false for if in lambda last next nil not or return self throw true try unless "
     "until use while"sv, "", 0},
    {"Slim", "slim", "slim"sv, "/!", "", "", "\"'", "", "", "", 8},
    {"Smali", "smali", "smali"sv, "#", "", "", "\"'", "", 
     "abstract annotation bridge constructor declared-synchronized enum final interface native private protected public static "
     "strictfp synchronized synthetic transient varargs volatile"sv, "", 0},
    {"Smalltalk", "smalltalk", "st"sv, "", "\"", "\"", "\"'", "", 
     "Eval Smalltalk and class current ensure extend false new nil not or primitive resume retry self signal subclass super "
     "thisContext true yourself"sv, "Namespace"sv, 0},
    {"SmPL", "smpl", "cocci"sv, "//", "/*", "*/", "\"'", "", "include using virtual when"sv, "", 0},
    {"SMT", "smt", "smt2 smt z3"sv, ";", "", "", "\"", "", 
     "FloatingPoint Nan RoundingMode abs and as assert check-sat check-sat-assuming continued-execution declare-const "
     "declare-fun declare-sort define-fun define-fun-rec define-sort distinct div divisible echo eq error exists false forall "
     "get-assertions get-assignment get-info get-model get-proof get-unsat-assumptions get-unsat-core immediate-exit incomplete "
     "is_int ite let memout mod neq not or par pop push reset reset-assertions sat select set-info set-logic set-option store "
     "success theory to_int to_real true unsat unsupported xor"sv, "Bool Int Real array unknown"sv, 0},
    {"Soong", "soong", "/Android.bp"sv, "//", "/*", "*/", "\"'", "", "", "", 0},
    {"SPARQL", "sparql", "sparql rq"sv, "#", "", "", "\"'", "", 
     "a add all as asc ask base bind bindings clear construct copy create default delete desc describe distinct drop false "
     "filter from graph having in insert into limit load minus move named offset optional prefix reduced select service silent "
     "to true undef union using values where with"sv, "", 0},
    {"SpiceDB Schema", "spicedb-schema", "zed"sv, "//", "/*", "*/", "\"'", "", "caveat definition import nil partial permission relation use with"sv, "expiration"sv, 0},
    {"SQF", "sqf", "sqf hqf"sv, "//", "/*", "*/", "\"'", "", 
     "#define #else #endif #ifdef #ifndef #include #undef __eval __exec __file__ __line__ _exception _foreachindex _this "
     "_thisfsm _thislist _thisscript _x and blufor break breakout breakto breakwith call case catch civilian confignull "
     "continue continuewith controlnull default displaynull do east else endl execfsm execvm exitwith false for foreach "
     "foreachmember foreachmemberagent foreachmemberteam from grpnull if independent linebreak locationnull nil not objnull "
     "opfor or pi preprocessfile preprocessfilelinenumbers private resistance scopename scriptnull sideambientlife sideempty "
     "sidelogic sideunknown spawn step switch tasknull teammembernull then throw to true try west while with"sv, "", 0},
    {"Squirrel", "squirrel", "nut"sv, "//", "/*", "*/", "\"'", "", 
     "base break case catch class clone const constructor default delete do else extends for foreach function if in instanceof "
     "local resume return static switch this throw try typeof while yield"sv, "", 0},
    {"Stan", "stan", "stan"sv, "//", "/*", "*/", "\"'", "", 
     "T auto break continue else export extern false fatal_error for if in print reject repeat return static struct target then "
     "true typedef until var while"sv, 
     "Phi Phi_approx abs acos acosh add_diag algebra_solver algebra_solver_newton append_array append_col append_row arg array "
     "asin asinh atan atan2 atanh bernoulli_cdf bernoulli_lccdf bernoulli_lcdf bernoulli_logit_glm_lpmf bernoulli_logit_glm_rng "
     "bernoulli_logit_lpmf bernoulli_logit_lupmf bernoulli_logit_rng bernoulli_lpmf bernoulli_lupmf bernoulli_rng "
     "bessel_first_kind bessel_second_kind beta beta_binomial_cdf beta_binomial_lccdf beta_binomial_lcdf beta_binomial_lpmf "
     "beta_binomial_lupmf beta_binomial_rng beta_cdf beta_lccdf beta_lcdf beta_lpdf beta_lupdf beta_neg_binomial_cdf "
     "beta_neg_binomial_lccdf beta_neg_binomial_lcdf beta_neg_binomial_lpmf beta_neg_binomial_lupmf beta_neg_binomial_rng "
     "beta_proportion_lccdf beta_proportion_lcdf beta_proportion_rng beta_rng binary_log_loss binomial_cdf binomial_lccdf "
     "binomial_lcdf binomial_logit_glm_lpmf binomial_logit_glm_lupmf binomial_logit_lpmf binomial_logit_lupmf binomial_lpmf "
     "binomial_lupmf binomial_rng block categorical_logit_lpmf categorical_logit_lupmf categorical_logit_rng categorical_lpmf "
     "categorical_lupmf categorical_rng cauchy_cdf cauchy_lccdf cauchy_lcdf cauchy_lpdf cauchy_lupdf cauchy_rng cbrt ceil "
     "chi_square_cdf chi_square_lccdf chi_square_lcdf chi_square_lpdf chi_square_lupdf chi_square_rng chol2inv "
     "cholesky_decompose cholesky_factor_corr cholesky_factor_cov choose col cols column_stochastic_matrix columns_dot_product "
     "columns_dot_self complex complex_matrix complex_row_vector complex_schur_decompose complex_vector conj corr_matrix "
     "corr_matrix_constrain corr_matrix_jacobian corr_matrix_unconstrain cos cosh cov_exp_quad cov_matrix cov_matrix_constrain "
     "cov_matrix_jacobian cov_matrix_unconstrain crossprod csr_extract csr_extract_u csr_extract_v csr_extract_w "
     "csr_matrix_times_vector csr_to_dense_matrix cumulative_sum dae dae_tol determinant diag_matrix diag_post_multiply "
     "diag_pre_multiply diagonal digamma dims dirichlet_lpdf dirichlet_lupdf dirichlet_rng discrete_range_cdf "
     "discrete_range_lccdf discrete_range_lcdf discrete_range_lpmf discrete_range_lupmf discrete_range_rng distance dot_product "
     "dot_self double_exponential_cdf double_exponential_lccdf double_exponential_lcdf double_exponential_lpdf "
     "double_exponential_lupdf double_exponential_rng e eigendecompose eigendecompose_sym eigenvalues eigenvalues_sym "
     "eigenvectors eigenvectors_sym erf erfc exp exp2 exp_mod_normal_cdf exp_mod_normal_lccdf exp_mod_normal_lcdf "
     "exp_mod_normal_lpdf exp_mod_normal_lupdf exp_mod_normal_rng expm1 exponential_cdf exponential_lccdf exponential_lcdf "
     "exponential_lpdf exponential_lupdf exponential_rng falling_factorial fdim fft fft2 floor fma fmax fmin fmod frechet_cdf "
     "frechet_lccdf frechet_lcdf frechet_lpdf frechet_lupdf frechet_rng gamma_cdf gamma_lccdf gamma_lcdf gamma_lpdf gamma_lupdf "
     "gamma_p gamma_q gamma_rng gaussian_dlm_obs_lpdf gaussian_dlm_obs_lupdf generalized_inverse get_imag get_real "
     "gp_dot_prod_cov gp_exp_quad_cov gp_exponential_cov gp_matern23_cov gp_matern52_cov gp_periodic_cov gumbel_cdf "
     "gumbel_lccdf gumbel_lcdf gumbel_lpdf gumbel_lupdf gumbel_rng head hmm_hidden_state_prob hmm_latent_rng hmm_marginal "
     "hypergeometric_1F0 hypergeometric_2F1 hypergeometric_3F2 hypergeometric_lpmf hypergeometric_lupmf hypergeometric_pFq "
     "hypergeometric_rng hypot identity_matrix inc_beta int int_step integrate_1d integrate_ode integrate_ode_adams "
     "integrate_ode_bdf integrate_ode_rk45 inv inv_Phi inv_chi_square_cdf inv_chi_square_lccdf inv_chi_square_lcdf "
     "inv_chi_square_lpdf inv_chi_square_lupdf inv_chi_square_rng inv_cloglog inv_erfc inv_fft inv_fft2 inv_gamma_cdf "
     "inv_gamma_lccdf inv_gamma_lcdf inv_gamma_lpdf inv_gamma_lupdf inv_gamma_rng inv_inc_beta inv_logit inv_sqrt inv_square "
     "inv_wishart_cholesky_rng inv_wishart_lpdf inv_wishart_lupdf inv_wishart_rng inverse inverse_spd is_inf is_nan lambert_w0 "
     "lambert_wm1 lbeta lchoose ldexp lgamma linspaced_array linspaced_int_array linspaced_row_vector linspaced_vector "
     "lkj_corr_cholesky_lpdf lkj_corr_cholesky_lupdf lkj_corr_cholesky_rng lkj_corr_lpdf lkj_corr_lupdf lkj_corr_rng lmgamma "
     "lmultiply log log10 log1m log1m_exp log1m_inv_logit log1p log1p_exp log2 log_determinant log_diff_exp "
     "log_falling_factorial log_inv_logit log_inv_logit_diff log_mix log_rising_factorial log_softmax log_sum_exp logistic_cdf "
     "logistic_lccdf logistic_lcdf logistic_lpdf logistic_lupdf logistic_rng logit loglogistic_cdf loglogistic_lpdf "
     "loglogistic_rng lognormal_cdf lognormal_lccdf lognormal_lcdf lognormal_lpdf lognormal_lupdf lognormal_rng "
     "lower_bound_constrain lower_bound_jacobian lower_bound_unconstrain machine_precision map_rect matrix matrix_exp "
     "matrix_exp_multiply matrix_power max mdivide_left_spd mdivide_left_tri_low mdivide_right_spd mdivide_right_tri_low mean "
     "min multi_gp_cholesky_lpdf multi_gp_cholesky_lupdf multi_gp_lpdf multi_gp_lupdf multi_normal_lpdf multi_normal_lupdf "
     "multi_normal_prec_lpdf multi_normal_prec_lupdf multi_normal_rng multi_student_t_lpdf multi_student_t_lupdf "
     "multi_student_t_rng multinomial_logit_lpmf multinomial_logit_lupmf multinomial_logit_rng multinomial_lpmf "
     "multinomial_lupmf multinomial_rng neg_binomial_2_cdf neg_binomial_2_lccdf neg_binomial_2_lcdf neg_binomial_2_log_lpmf "
     "neg_binomial_2_log_lupmf neg_binomial_2_log_rng neg_binomial_2_lpmf neg_binomial_2_lupmf neg_binomial_2_rng "
     "neg_binomial_cdf neg_binomial_lccdf neg_binomial_lcdf neg_binomial_lpmf neg_binomial_lupmf neg_binomial_rng "
     "negative_infinity norm norm1 norm2 normal_cdf normal_id_glm_lpdf normal_id_glm_lupdf normal_lccdf normal_lcdf normal_lpdf "
     "normal_lupdf normal_rng not_a_number num_elements ode_adams ode_adams_tol ode_adjoint_tol_ctl ode_bdf ode_bdf_tol "
     "ode_ckrk ode_ckrk_tol ode_rk45 ode_rk45_tol one_hot_array one_hot_int_array one_hot_row_vector one_hot_vector ones_array "
     "ones_int_array ones_row_vector ones_vector ordered ordered_constrain ordered_jacobian ordered_logistic_lpmf "
     "ordered_logistic_lupmf ordered_logistic_rng ordered_probit_lpmf ordered_probit_lupmf ordered_probit_rng "
     "ordered_unconstrain owens_t pareto_cdf pareto_lccdf pareto_lcdf pareto_lpdf pareto_lupdf pareto_rng pareto_type_2_cdf "
     "pareto_type_2_lccdf pareto_type_2_lcdf pareto_type_2_lpdf pareto_type_2_lupdf pareto_type_2_rng pi poisson_cdf "
     "poisson_lccdf poisson_lcdf poisson_log_glm_lpmf poisson_log_glm_lupmf poisson_log_lpmf poisson_log_lupmf poisson_log_rng "
     "poisson_lpmf poisson_lupmf poisson_rng polar positive_infinity positive_ordered pow prod proj qr qr_Q qr_R qr_thin "
     "qr_thin_Q qr_thin_R quad_form quad_form_diag quad_form_sym quantile rank rayleigh_cdf rayleigh_lccdf rayleigh_lcdf "
     "rayleigh_lpdf rayleigh_lupdf rayleigh_rng real reduce_sum rep_array rep_matrix rep_row_vector rep_vector reverse "
     "rising_factorial round row row_stochastic_matrix row_vector rows rows_dot_product rows_dot_self sd segment simplex "
     "simplex_constrain simplex_jacobian simplex_unconstrain sin singular_values sinh size skew_normal_cdf skew_normal_lccdf "
     "skew_normal_lcdf skew_normal_lpdf skew_normal_lupdf skew_normal_rng softmax solve_newton solve_newton_tol solve_powell "
     "solve_powell_tol sort_asc sort_desc sort_indices_asc sort_indices_desc sqrt sqrt2 square squared_distance std_normal_cdf "
     "std_normal_lccdf std_normal_lcdf std_normal_log_qf std_normal_lpdf"sv, 0},
    {"Stata", "stata", "do ado doh ihlp mata matah sthlp"sv, "*", "/*", "*/", "\"'", "", 
     "about ac ac_7 acprplot acprplot_7 adjust ado adopath adoupdate alpha ameans an ano anov anova anova_estat anova_terms "
     "anovadef aorder ap app appe appen append arch arch_dr arch_estat arch_p archlm areg areg_p args arima arima_dr "
     "arima_estat arima_p as asmprobit asmprobit_estat asmprobit_lf asmprobit_mfx__dlg asmprobit_p ass asse asser assert avplot "
     "avplot_7 avplots avplots_7 bcskew0 bgodfrey binreg bip0_lf biplot bipp_lf bipr_lf bipr_p biprobit bitest bitesti bitowt "
     "blogit bmemsize boot bootsamp bootstrap bootstrap_8 boxco_l boxco_p boxcox boxcox_6 boxcox_p bprobit br break brier bro "
     "brow brows browse brr brrstat bs bs_7 bsampl_w bsample bsample_7 bsqreg bstat bstat_7 bstat_8 bstrap bstrap_7 by bys "
     "bysort ca ca_estat ca_p cabiplot camat canon canon_8 canon_8_p canon_estat canon_p cap caprojection capt captu captur "
     "capture cat cc cchart cchart_7 cci cd censobs_table centile cf char chdir checkdlgfiles checkestimationsample "
     "checkhlpfiles checksum chelp ci cii cl class classutil clear cli clis clist clo clog clog_lf clog_p clogi clogi_sw clogit "
     "clogit_lf clogit_p clogitp clogl_sw cloglog clonevar close clslistarray cluster cluster_measures cluster_stop "
     "cluster_tree cluster_tree_8 clustermat cmdlog cnr cnre cnreg cnreg_p cnreg_sw cnsreg codebook collaps4 collapse "
     "colormult_nb colormult_nw compare compress conf confi confir confirm conren cons const constr constra constrai constrain "
     "constraint continue contract copy copyright copysource cor corc corr corr2data corr_anti corr_kmo corr_smc corre correl "
     "correla correlat correlate corrgram cou coun count cox cox_p cox_sw coxbase coxhaz coxvar cprplot cprplot_7 crc cret "
     "cretu cretur creturn cross cs cscript cscript_log csi ct ct_is ctset ctst_5 ctst_st cttost cumsp cumsp_7 cumul cusum "
     "cusum_7 cutil d datasig datasign datasigna datasignat datasignatu datasignatur datasignature datetof db dbeta de dec deco "
     "decod decode deff des desc descr descri describ describe destring dfbeta dfgls dfuller di di_g dir dirstats dis discard "
     "disp disp_res disp_s displ displa display distinct do doe doed doedi doedit dotplot dotplot_7 dprobit drawnorm drop ds "
     "ds_util dstdize duplicates durbina dwstat dydx e ed edi edit egen eivreg else emdef en enc enco encod encode end eq erase "
     "ereg ereg_lf ereg_p ereg_sw ereghet ereghet_glf ereghet_glf_sh ereghet_gp ereghet_ilf ereghet_ilf_sh ereghet_ip eret "
     "eretu eretur ereturn err erro error est est_cfexist est_cfname est_clickable est_expand est_hold est_table est_unhold "
     "est_unholdok estat estat_default estat_summ estat_vce_only esti estimates etodow etof etomdy ex exi exit expand expandcl "
     "fac fact facto factor factor_estat factor_p factor_pca_rotated factor_rotate factormat fcast fcast_compute fcast_graph "
     "fdades fdadesc fdadescr fdadescri fdadescrib fdadescribe fdasav fdasave fdause fh_st file filefilter fillin find_hlp_file "
     "findfile findit findit_7 fit fl fli flis flist for for5_0 foreach form forma format forv forva forval forvalu forvalue "
     "forvalues fpredict frac_154 frac_adj frac_chk frac_cox frac_ddp frac_dis frac_dv frac_in frac_mun frac_pp frac_pq frac_pv "
     "frac_wgt frac_xo fracgen fracplot fracplot_7 fracpoly fracpred fron_ex fron_hn fron_p fron_tn fron_tn2 frontier ftodate "
     "ftoe ftomdy ftowdate g gamhet_glf gamhet_gp gamhet_ilf gamhet_ip gamma gamma_d2 gamma_p gamma_sw gammahet gdi_hexagon "
     "gdi_spokes ge gen gene gener genera generat generate genrank genstd genvmean gettoken gl gladder gladder_7 glim_l01 "
     "glim_l02 glim_l03 glim_l04 glim_l05 glim_l06 glim_l07 glim_l08 glim_l09 glim_l10 glim_l11 glim_l12 glim_lf glim_mu "
     "glim_nw1 glim_nw2 glim_nw3 glim_p glim_v1 glim_v2 glim_v3 glim_v4 glim_v5 glim_v6 glim_v7 glm glm_6 glm_p glm_sw glmpred "
     "glo glob globa global glogit glogit_8 glogit_p gmeans gnbre_lf gnbreg gnbreg_5 gnbreg_p gomp_lf gompe_sw gomper_p "
     "gompertz gompertzhet gomphet_glf gomphet_glf_sh gomphet_gp gomphet_ilf gomphet_ilf_sh gomphet_ip gphdot gphpen gphprint "
     "gprefs gprobi_p gprobit gprobit_8 gr gr7 gr_copy gr_current gr_db gr_describe gr_dir gr_draw gr_draw_replay gr_drop "
     "gr_edit gr_editviewopts gr_example gr_example2 gr_export gr_print gr_qscheme gr_query gr_read gr_rename gr_replay gr_save "
     "gr_set gr_setscheme gr_table gr_undo gr_use graph graph7 grebar greigen greigen_7 greigen_8 grmeanby grmeanby_7 "
     "gs_fileinfo gs_filetype gs_graphinfo gs_stat gsort gwood h hadimvo hareg hausman haver he heck_d2 heckma_p heckman "
     "heckp_lf heckpr_p heckprob hel help hereg hetpr_lf hetpr_p hetprob hettest hexdump hilite hist hist_7 histogram hlogit "
     "hlu hmeans hotel hotelling hprobit hreg hsearch icd9 icd9_ff icd9p if iis impute imtest in inbase include inf infi infil "
     "infile infix inp inpu input ins insheet insp inspe inspec inspect integ inten intreg intreg_7 intreg_p intrg2_ll intrg_ll "
     "intrg_ll2 ipolate iqreg ir irf irf_create irfm iri is_svy is_svysum isid istdize ivprob_1_lf ivprob_lf ivprobit "
     "ivprobit_p ivreg ivreg_footnote ivtob_1_lf ivtob_lf ivtobit ivtobit_p jackknife jacknife jknife jknife_6 jknife_8 jkstat "
     "joinby kalarma1 kap kap_3 kapmeier kappa kapwgt kdensity kdensity_7 keep ksm ksmirnov ktau kwallis l la lab labe label "
     "labelbook ladder levels levelsof leverage lfit lfit_p li lincom line linktest lis list lloghet_glf lloghet_glf_sh "
     "lloghet_gp lloghet_ilf lloghet_ilf_sh lloghet_ip llogi_sw llogis_p llogist llogistic llogistichet lnorm_lf lnorm_sw "
     "lnorma_p lnormal lnormalhet lnormhet_glf lnormhet_glf_sh lnormhet_gp lnormhet_ilf lnormhet_ilf_sh lnormhet_ip lnskew0 "
     "loadingplot"sv, "", 2},
    {"SugarSS", "sugarss", "sss"sv, "//", "/*", "*/", "\"'", "", 
     "abbr acronym aliceblue altespitze altrosa antikvitt antikweiß antiquewhite aqua aquamarinblau aquamarine area arguments "
     "arshin article aside audio azure background-color background-position backstein base beige big biskuit bisque black "
     "blackness blanchedalmond blassegoldrunenfarbe blasstürkis blau blauviolett blektgrön blektgyllenröd blektturkos blend "
     "blockquote blue blueviolet blå blågrön blålila blütenweiß body border-bottom-color border-bottom-width border-left-color "
     "border-left-width border-right-color border-right-width border-spacing border-top-color border-top-width bottom br brown "
     "burlywood button cadetblue calc canvas caption ch chartreuse chiffongelb chiffongul chocolate choklad cite clip cm code "
     "col colgroup color color-stop contrast coral cornflowerblue cornsilk cremigeminze crimson cyan darkblue darkcyan "
     "darkgoldenrod darkgray darkgreen darkgrey darkkhaki darkmagenta darkolivegreen darkorange darkorchid darkred darksalmon "
     "darkseagreen darkslateblue darkslategray darkslategrey darkturquoise darkviolet datalist dd deeppink deepskyblue deg del "
     "details dfn dialog dimgray dimgrey distel div djuphimmelblå djuprosa dl dodgerblue dpcm dpi dt dunkelblau dunkelgrau "
     "dunkelgrün dunkelkhaki dunkelmagenta dunkelolivgrün dunkelorange dunkelrot dunkeltürkis dunkelviolett "
     "dunklegoldrunenfarbe dunklelachsfarbe dunkleorchidee dunklesschieferblau dunklesseegrün dyuim eisfarben elfenbein "
     "elfenben else em eventsource ex false fieldset figcaption figure firebrick floralwhite font-size font-weight footer for "
     "forestgreen form frame frameset from frühlingsgrün fuchsia fut gainsboro gammelrosa gedimmtesgrau geisterweiß gelb "
     "gelbbraun gelbgrün ghostwhite gold goldenrod grad grasgrün grau gray green greenyellow grey grummelgrå gräsgrön grå grön "
     "gröngul grün grüngelb gul gulbrun gulgrön hautfarben havsgrön head header height hellblau hellelachsfarbe "
     "helleshimmelblau helleskorallenrot hellesschiefergrau hellesseegrün hellesstahlblau hellgelb hellgrau hellgrün hellrosa "
     "helltürkis hetrosa hgroup himmelblau himmelblå honeydew honigmelone honungsmelon hotpink hr html hudfärg hwb if iframe "
     "img in indianred indigo indischrot indiskröd input ins is isfärg isnt ivory kadettenblau kadettenblå kangaroo karmesinrot "
     "kastanie kastanj kbd kex khaki koala koralle koraller kornblumenblau kornblå krickentengrün label lachsfarben lavendel "
     "lavendelrosa lavender lavenderblush lawngreen laxrosa left legend leinen lemonchiffon letter-spacing leuchtendrosa li "
     "lightblue lightcoral lightcyan lightgoldenrodyellow lightgray lightgreen lightgrey lightness lightpink lightsalmon "
     "lightseagreen lightskyblue lightslategray lightslategrey lightsteelblue lightyellow lila lime limegreen limegrön limone "
     "limonengrün line-height linen liniya link linnen ljusblå ljuselaxrosa ljusgrå ljusgrön ljusgul ljushavsgrön ljushimmelblå "
     "ljuskorall ljusrosa ljusskiffergrå ljusstålblå ljusturkos magenta main mais majs mandelvit mandelweiß margin-bottom "
     "margin-left margin-right margin-top marinblå marineblau marineblå mark maroon max-height max-width mediumaquamarine "
     "mediumblue mediumorchid mediumpurple mediumseagreen mediumslateblue mediumspringgreen mediumturquoise mediumvioletred "
     "menu meta meter midnattsblå midnightblue milia min-height min-width mintcream mintkräm mistyrose mitternachtsblau mm "
     "moccasin mokassin muschel mörkblå mörkgrå mörkgrön mörkgyllenröd mörkkhaki mörklaxrosa mörklila mörkolivgrön mörkorange "
     "mörkorchidee mörkrosa mörkröd mörkskifferblått mörkturkos mörkväxtgräs nav navajovitt navajoweiß navajowhite navy "
     "noframes nogot noscript not null ol oldlace olive olivedrab olivgrönbrun olivgrünbraun opacity optgroup orange orangered "
     "orangerot orangeröd orchid orchidee outline-color outline-offset outline-width output padding-bottom padding-left "
     "padding-right padding-top palegoldenrod palegreen paleturquoise palevioletred papayakräm papayawhip param pc peachpuff "
     "persikopuff persinningblau perst peru pfirsich pflaume piad pink plommon plum powderblue pre progress pt purple px rad "
     "rauchfarben rebeccapurple red rem return rgb rgba right rosa rosigesbraun rosybrown rot royalblau royalblue royalblå röd "
     "saddlebrown sadelbrun salmon samp sandbraun sandbrun sandybrown sattelbraun saturation sazhen schieferblau schiefergrau "
     "schneeweiß schokolade schwarz script seagreen seashell section seegrün select shade sienna siennaerde silber silver "
     "skifferblå skiffergrå skogsgrön skojarblå skyblue skärbrun slateblue slategray slategrey snow snäcka snövit sotka span "
     "spets springgreen spökvit stahlblau staubfarbend steelblue strike strong style stålblå sub summary sup svart svg table "
     "tan taubenblau tbody td teal tegelsten text-indent text-shadow textarea tfoot th thead thistle tiefhimmelblau tiefrosa "
     "tint tistel title to tochka tomat tomate tomato top tr true true-blue tt turkos turquoise türkis ul unless var vatten "
     "vb-green vegemite veilchen vershok versta vertical-align vete vh video violet violett visibility vit vitrök vitsippa vm "
     "vmin vårgrön waldgrün wasser weizen weiß wheat white whiteness whitesmoke width word-spacing yellow yellowgreen z-index"sv, 
     "abajo address alto ancho anführungszeichen animation animation-abspiel-zustand animation-dauer animation-füll-methode "
     "animation-name animation-richtung animation-takt-funktion animation-verzögerung animering animering-fyllnads-metod "
     "animering-fördröjning animering-längd animering-namn animering-riktning animering-spelning-status "
     "animering-tajming-funktion animering-upprepning-antal anzeige arriba außenabstand außenabstand-links außenabstand-oben "
     "außenabstand-rechts außenabstand-unten bakgrund bakgrund-bilaga bakgrund-bild bakgrund-färg bakgrund-klipp "
     "bakgrund-position bakgrund-storlek bakgrund-upprepning bakgrund-ursprung beschnitt beschriftung-seite bildtext-sida "
     "bindestreck bokstav-mellanrum botten bredd breite citat colour deckkraft derecha ebene espaciado farbe filter flex "
     "flex-fluss flex-flöde flex-förminskning flex-grund flex-grundlage flex-omslutning flex-richtung flex-rikting "
     "flex-schrumpfen flex-umbruch flex-wachsem flex-ökning flota flyt fondo färg föräldralösa größenänderung hintergrund "
     "hintergrund-befestigung hintergrund-beschnitt hintergrund-bild hintergrund-farbe hintergrund-größe hintergrund-position "
     "hintergrund-ursprung hintergrund-wiederholung hurenkinder höger höhe höjd inhalt inhalt-ausrichten innehåll innenabstand "
     "innenabstand-left innenabstand-oben innenabstand-rechts innenabstand-unten izquierda justera-innehåll kant kant-avstånd "
     "kant-bild kant-bild-bredd kant-bild-början kant-bild-källa kant-bild-snitt kant-bild-upprepning kant-botten "
     "kant-botten-bredd kant-botten-färg kant-botten-höger-radie kant-botten-stil kant-botten-vänster-radie kant-bredd "
     "kant-färg kant-höger kant-höger-bredd kant-höger-färg kant-höger-stil kant-kollaps kant-radie kant-stil kant-topp "
     "kant-topp-bredd kant-topp-färg kant-topp-höger-radie kant-topp-stil kant-topp-vänster-radie kant-vänster "
     "kant-vänster-bredd kant-vänster-färg kant-vänster-stil kasten-bemessung kasten-schatten klipp klären kolumn kolumn-antal "
     "kolumn-bredd kolumn-fyllning kolumn-linje kolumn-linje-bredd kolumn-linje-färg kolumn-linje-stil kolumn-mellanrum "
     "kolumn-spann kontur kontur-abstand kontur-bredd kontur-breite kontur-farbe kontur-färg kontur-stil leere-zellen "
     "linje-brytning linje-höjd links lista-stil lista-stil-bild lista-stil-position lista-stil-typ listen-stil "
     "listen-stil-bild listen-stil-position listen-stil-typ luftrum låda-kalibrering låda-skugga map marginal marginal-botten "
     "marginal-höger marginal-topp marginal-vänster max-bredd max-breite max-höhe max-höjd min-bredd min-breite min-höhe "
     "min-höjd muspekare nivå oben object opacitet option ord-avstånd ord-brytning ord-omslutning ordning pekare-händelser "
     "perspektiv perspektiv-ursprung perspektive perspektive-ursprung position puntero rahmen rahmen-abstand rahmen-bild "
     "rahmen-bild-anfang rahmen-bild-breite rahmen-bild-quelle rahmen-bild-schnitt rahmen-bild-wiederholung rahmen-breite "
     "rahmen-farbe rahmen-kollaps rahmen-links rahmen-links-breite rahmen-links-farbe rahmen-links-stil rahmen-oben "
     "rahmen-oben-breite rahmen-oben-farbe rahmen-oben-links-radius rahmen-oben-rechts-radius rahmen-oben-stil rahmen-radius "
     "rahmen-rechts rahmen-rechts-breite rahmen-rechts-farbe rahmen-rechts-stil rahmen-stil rahmen-unten rahmen-unten-breite "
     "rahmen-unten-farbe rahmen-unten-links-radius rahmen-unten-rechts-radius rahmen-unten-stil rechts redondeado reihenfolge "
     "rensa räknare-återställ räknare-ökning schreib-richtung schrift schrift-familie schrift-gewicht schrift-größe "
     "schrift-größe-einstellen schrift-stil schrift-variante schusterjungen sichtbarkeit skriv-rikting spalte-anzahl "
     "spalte-breite spalte-füllung spalte-linie spalte-linie-breite spalte-linie-farbe spalte-linie-stil spalte-lücke "
     "spalte-spanne spalten stoppning stoppning-botten stoppning-höger stoppning-left stoppning-topp storleksändra synlighet "
     "tab-größe tab-storlek tabell-layout tabelle-gestaltung text-ausrichten text-dekoration text-einrückung text-indrag "
     "text-inriktning text-omvanlda text-orientierung text-rendering text-riktning text-schatten text-skugga text-umformung "
     "text-verzierung text-wiedergabe text-överflöde text-überlauf time tomma-celler topp trennstriche typsnitt typsnitt-familj "
     "typsnitt-stil typsnitt-storlek typsnitt-storlek-justering typsnitt-variant typsnitt-vikt umlaufen unicode-bidi unten "
     "vertikal-riktning vertikale-ausrichtung visa vänster weißraum wort-abstand wort-umbruch wort-umschlag zed-index "
     "zeichen-abstand zeiger zeiger-ereignisse zeilen-höhe zeilen-umbruch zähler-erhöhen zähler-zurücksetzen"sv, 0},
    {"SuperCollider", "supercollider", "scd"sv, "//", "/*", "*/", "\"'", "", 
     "arg boolean break byte case catch char class const continue debugger default delete do double else enum export extends "
     "false final finally float for function goto if implements import in inf instanceof int interface let long native new nil "
     "package private protected public return short static super switch synchronized throw throws transient true try typeof var "
     "void volatile while with"sv, 
     "Array Boolean Date Error Function Number Object Packages RegExp String isFinite isNaN parseFloat parseInt this "
     "thisFunction thisFunctionDef thisMethod thisProcess thisThread"sv, 0},
    {"SurrealQL", "surrealql", "surql"sv, "--", "", "", "\"'", "", 
     "@and @or AFTER ALTER AS BEFORE CONTAINSSOME DEFINE FALSE False IS NONE NULL OVERWRITE TRUE TYPE True access add after "
     "algorithm all allinside alpha alter always analyze analyzer and anyinside api as asc ascending ascii assert async at "
     "audience authenticate auto backend batch bearer before begin bindings blank bm25 break bucket by camel cancel "
     "capabilities capacity cascade changefeed changes chebyshev class collate columns comment commit compact compatibility "
     "complexity computed concurrently config constraint contains containsall containsany containsnone containsnot containssome "
     "content context continue cosine cosine_normalized create database db default defer define definer degree delete depth "
     "desc descending diff digest dimension diskann dist distance distinct doc_ids_cache doc_ids_order doc_lengths_cache "
     "doc_lengths_order drop duplicate duration eddsa edgengram edges efc else end enforced es256 es384 es512 euclidean event "
     "exclude existing exists expired explain expunge extend_candidates extension fallback false fetch field fields filters "
     "flexible for format from full fulltext function functions get grant graphql graphql_alias graphql_deprecated group "
     "hamming hashed_vector highlights hnsw hs256 hs384 hs512 if ignore in include index info inline inner_product insert "
     "inside intersects into introspection invoker is isolation issuer jaccard jwks jwt keep_pruned_connections key kill kv "
     "l_build let level lightweight limit live lm lowercase m0 manhattan mapper materialize max maxdepth merge middleware "
     "migrate minkowski module mtree mtree_cache namespace ngram no noindex none noneinside normal not notinside ns null nulls "
     "numeric omit on only or order original out outside overwrite parallel param passhash passscram password patch pearson "
     "permissions postings_cache postings_order prepare ps256 ps384 ps512 punct purge put query_timeout read readonly rebuild "
     "record reference references refresh reject relate relation remove rename replace retry return revoke revoked roles root "
     "rows rs256 rs384 rs512 sc schemaful schemafull schemaless scope search security segment select sequence session show "
     "signatures signer signin signup since sleep snowball spatial split sql staleness start strict structure system table "
     "tables tb tempfiles terms_cache terms_order then throw timeout to token tokenizers trace transaction true type undeclared "
     "unique unset unsigned update uppercase upsert url use user using value values version when where with withaccess"sv, "any f16 f32 f64 i16 i32 i64 i8 option set u8"sv, 0},
    {"Survex data", "survex-data", "", ";", "", "", "\"", "", "", "", 0},
    {"Sway", "sway", "", "//", "/*", "*/", "\"'", "", 
     "Self abi abstract as asm async await become box break const continue crate dep do dyn else enum extern false final fn for "
     "if impl in let loop macro match move mut override priv pub ref return static struct super trait true try type typeof "
     "union unsafe unsized use virtual where while yield"sv, "Err None Ok Some bool char f32 f64 i128 i16 i32 i64 i8 isize str u128 u16 u32 u64 u8 usize"sv, 0},
    {"SysML", "sysml", "sysml"sv, "//", "/*", "*/", "\"'", "", 
     "about abstract accept action actor after alias all allocate allocation analysis and as assert assign assoc assume at "
     "attribute behavior bind binding by calc case chain chains choice class classifier comment composite concern conjugate "
     "conjugates conjugation connect connection connector const constant constraint crosses datatype decide deep def default "
     "defined dependency derived differences disjoining disjoint do doc done else end entry enum event exhibit exit expose expr "
     "false feature featured featuring filter first flow for fork frame from function hastype history if implies import in "
     "include individual inout interaction interface intersects inv inverse inverting istype item join junction language "
     "library locale loop member merge message meta metaclass metadata multiplicity namespace new nonunique not null objective "
     "occurrence of or ordered out package parallel part perform port portion predicate private protected public redefines "
     "redefinition ref references render rendering rep require requirement return satisfy send shallow snapshot specialization "
     "specializes stakeholder standard state step struct subclassifier subject subset subsets subtype succession terminate then "
     "timeslice to transition true type typed typing unions until use variant variation verification verify via view viewpoint "
     "when while xor"sv, "bool"sv, 0},
    {"Talon", "talon", "talon"sv, "#", "", "", "\"'", "", "alt change cmd ctrl down repeat shift start stop super up win"sv, "", 8},
    {"Tea", "tea", "tea"sv, "#", "", "", "\"'", "", "as break call define else false foreach if in null reverse template true"sv, "", 0},
    {"Teal", "teal", "tl"sv, "//", "", "", "\"'", "", 
     "Accounts Amount ApplicationArgs ApplicationID ApprovalProgram AssetAmount AssetBalance AssetClawback AssetCloseTo "
     "AssetDecimals AssetDefaultFrozen AssetFreeze AssetFrozen AssetManager AssetMetadataHash AssetName AssetReceiver "
     "AssetReserve AssetSender AssetTotal AssetURL AssetUnitName ClearState ClearStateProgram CloseOut CloseRemainderTo "
     "ConfigAsset ConfigAssetClawback ConfigAssetDecimals ConfigAssetDefaultFrozen ConfigAssetFreeze ConfigAssetManager "
     "ConfigAssetMetadataHash ConfigAssetName ConfigAssetReserve ConfigAssetTotal ConfigAssetURL ConfigAssetUnitName "
     "CurrentApplicationID DeleteApplication Fee FirstValid FirstValidTime FreezeAsset FreezeAssetAccount FreezeAssetFrozen "
     "GroupIndex GroupSize LastValid LatestTimestamp Lease LogicSigVersion MaxTxnLife MinBalance MinTxnFee NoOp Note "
     "NumAccounts NumAppArgs OnCompletion OptIn Receiver RekeyTo Round SelectionPK Sender TxID Type TypeEnum UpdateApplication "
     "VoteFirst VoteKeyDilution VoteLast VotePK XferAsset ZeroAddress"sv, "", 0},
    {"templ", "templ", "templ"sv, "//", "<!--", "-->", "\"'", "", "css else if script templ"sv, "", 0},
    {"Terra", "terra", "", "//", "/*", "*/", "\"'", "", 
     "_G _VERSION and break do else elseif end false for function if in local nil not or repeat return self terra then true "
     "until while"sv, "", 0},
    {"Terraform Template", "terraform-template", "tftpl"sv, "#", "", "", "\"'", "", "else endfor endif false for if in null true"sv, 
     "any bool check data import list locals map module number object output provider resource set string terraform tuple "
     "variable"sv, 0},
    {"TI Program", "ti-program", "8xp 8xp.txt"sv, "#", "", "", "\"'", "", 
     "Ans BLACK BLUE BROWN Black Blue Brown CENTER DARKGRAY DarkGray DelVar Else End ExecLib For GRAY GREEN Goto GraphColor "
     "GraphStyle Gray Green If LEFT LTBLUE LTGRAY Lbl LtBlue LtGray MAGENTA MEDGRAY Magenta MedGray Menu NAVY Navy ORANGE "
     "OpenLib Orange Pause RED RIGHT Red Repeat Return Stop Then WHITE Wait While White YELLOW Yellow cuberoot not sqrt "
     "squareroot xroot"sv, "", 8},
    {"TL-Verilog", "tl-verilog", "tlv"sv, "//", "/*", "*/", "\"'", "", 
     "alias always always_comb always_ff always_latch assert assign assume automatic before begin bind bins binsof break case "
     "casex casez cell chandle class clocking config const constraint context continue cover covergroup coverpoint cross "
     "deassign default defparam design disable dist do edge else end endcase endclass endclocking endconfig endfunction "
     "endgenerate endgroup endinterface endmodule endpackage endprimitive endprogram endproperty endsequence endspecify "
     "endtable endtask enum event expect export extends extern final first_match for force foreach forever fork forkjoin "
     "function generate genvar highz0 highz1 if iff ifnone ignore_bins illegal_bins import incdir initial inside instance "
     "interface intersect join join_any join_none large liblist library local localparam logic longint macromodule matches "
     "medium modport module negedge new noshowcancelled null package packed parameter posedge primitive priority program "
     "property protected pull0 pull1 pulsestyle_ondetect pulsestyle_onevent pure rand randc randcase randomize randsequence "
     "realtime ref reg release repeat return scalared sequence shortint shortreal showcancelled signed small solve specify "
     "specparam srandom static strong0 strong1 struct super supply0 supply1 table tagged task this throughout timeprecision "
     "timeunit tri tri0 tri1 triand triggered trior trireg type typedef union unique unsigned use uwire var vectored virtual "
     "wait wait_order wand weak0 weak1 while wildcard wire with within wor"sv, 
     "and bit buf bufif0 bufif1 byte cmos inout input int integer nand nmos nor not notif0 notif1 or output pmos pulldown "
     "pullup rcmos real rnmos rpmos rtranif0 rtranif1 std string time tran tranif0 tranif1 void xnor xor"sv, 0},
    {"TLA", "tla", "tla"sv, "\\*", "(*", "*)", "\"", "", 
     "ACTION ASSUME ASSUMPTION AXIOM BY CASE CHOOSE CONSTANT CONSTANTS COROLLARY DEF DEFINE DEFS DOMAIN ELSE ENABLED EXCEPT "
     "EXTENDS FALSE HAVE HIDE IF IN INSTANCE LAMBDA LEMMA LET LOCAL MODULE NEW OBVIOUS OMITTED ONLY OTHER PICK PROOF "
     "PROPOSITION PROVE QED RECURSIVE SF_ STATE SUBSET SUFFICES TAKE TEMPORAL THEN THEOREM TRUE UNCHANGED UNION USE VARIABLE "
     "VARIABLES WF_ WITH WITNESS"sv, "BOOLEAN STRING"sv, 0},
    {"TMDL", "tmdl", "tmdl"sv, "//", "", "", "\"'", "", "DataSource Expression False Null True"sv, "bool byte char decimal double dynamic float int long object sbyte short string uint ulong ushort void"sv, 0},
    {"Toit", "toit", "toit"sv, "//", "/*", "*/", "\"'", "", 
     "abstract and as assert break call class constructor continue else export extends false finally for if implements import "
     "interface is it mixin monitor not null operator or return show static super this throw true try unreachable while with"sv, "any bool bool? float float? int int? none string string?"sv, 0},
    {"Tolk", "tolk", "tolk"sv, "//", "/*", "*/", "\"'", "", 
     "Cell any_address as asm assert break builder builtin catch cell coins const continuation continue contract do else enum "
     "export false for fun get global if import is lazy match mutate namespace null private readonly repeat return self slice "
     "struct throw tolk true try type val var varint16 varint32 varuint16 varuint32 while"sv, "address array bool dict int map never string tuple unknown void"sv, 0},
    {"Turing", "turing", "tu"sv, "%", "", "", "\"", "", 
     "#else #elsif PI addressint all and assert begin bind body break by case checked class close collection const decreasing "
     "deferred div end enum exit export external false fcn flexible for fork forward free function get handler if implement "
     "import inherit init int1 int2 int4 invariant label lower mod module monitor nat1 nat2 nat4 new nil not objectclass of "
     "opaque open or pause pervasive post pre proc procedure process put quit read real4 real8 record register rem result "
     "return seek self shl shr signal skip tag tell to true type unchecked union unqualified upper var wait write xor"sv, 
     "Concurrency Config Dir Draw Error ErrorNum Exceptions File Font GUI Input Joystick Keyboard Limits Math Mouse Music Net "
     "PC Pic RGB Rand Sprite Str Stream Sys Text Time TypeConv View Window anyclass array bits boolean char int nat real string "
     "unit"sv, 0},
    {"Turtle", "turtle", "ttl"sv, "#", "", "", "\"'", "", 
     "@base @prefix ALL AS ASC ASK BASE BY CONSTRUCT COPY CREATE DATA DEFAULT DELETE DESC DESCRIBE DROP FILTER FROM GRAPH "
     "HAVING INTO LIMITED MOVE NAMED OFFSET PREFIX REDUCED SERVICE USING VALUES WHERE base false prefix true"sv, "", 0},
    {"TXL", "txl", "txl"sv, "//", "/*", "*/", "\"'", "", 
     "all assert by comments compounds construct deconstruct define elifdef elifn elifndef else end endif export external "
     "function if ifdef ifn ifndef import include keys match not pragma redefine replace rule skipping then tokens undef "
     "undefine where"sv, "", 0},
    {"TypeSpec", "typespec", "tsp"sv, "//", "/*", "*/", "\"'", "", 
     "alias const dec enum extends extern false fn import init interface internal is model namespace op scalar true typeof "
     "union using valueof"sv, "", 0},
    {"ucode", "ucode", "uc"sv, "//", "/*", "*/", "\"'", "", 
     "asgn bang bscan cat ccase chfail coact cofail compl coret create cset diff div dup efail einit end eqv eret error escan "
     "esusp field goto init int inter invoke keywd lconcat lexeq lexge lexgt lexle lexlt lexne limit llist lsusp mark mark0 "
     "minus mod mult neg neqv nonnull noop null number numeq numge numgt numle numlt numne pfail plus pnull pop power pret proc "
     "psusp push1 pushn1 random rasgn rcv rcvbk real refresh rswap sdup sect size snd sndbk str subsc swap tabmat tally toby "
     "trace unmark value var"sv, "", 0},
    {"Uiua", "uiua", "ua"sv, "#", "", "", "\"'", "", 
     "bra brac brack bracke bracket do fil fill for fork pat path patt patte patter pattern recur sw swi swit switc switch try "
     "und unde under"sv, 
     "abo abov above ant anti bac back backw backwa backwar backward bel belo below bot both by cas case comptime con cont "
     "conte conten content der deri deriv deriva derivat derivati derivativ derivative dip dump eve ever evert fol fold ga gap "
     "gro grou group inte integ integr integra integral inv inve inven invent invento inventor inventory memo obv obve obver "
     "obvers obverse off on par part parti partit partiti partitio partition pool quote rea reac reach red redu reduc reduce "
     "rep repe repea repeat row rows sca scan self spawn st ste sten stenc stenci stencil tab tabl table tup tupl tuple tuples "
     "un wit with"sv, 0},
    {"Uno", "uno", "uno"sv, "//", "/*", "*/", "\"'", "csharp", "", "", 0},
    {"Untyped Plutus Core", "untyped-plutus-core", "uplc"sv, "--", "{-", "-}", "\"'", "", "False True builtin con delay error force lam program"sv, "bool bytestring integer list pair string unit"sv, 0},
    {"UrWeb", "urweb", "ur urs"sv, "", "(*", "*)", "\"", "", 
     "EQUAL GREATER LESS NONE SOME abstraction abstype and andalso as before case datatype do else end eqtype exception exn "
     "false fn fun functor handle if in include infix infixr let local nil nonfix not of op open orelse overload print raise "
     "rec ref sharing sig signature struct structure substring then true type val vector where while with withtype word"sv, "array bool char int list option real string unit"sv, 0},
    {"V", "v", "", "//", "/*", "*/", "\"'", "", 
     "always always_comb always_ff always_latch and assign automatic begin break buf bufif0 bufif1 case casex casez cmos const "
     "continue deassign default defparam disable do edge else end endcase endfunction endgenerate endmodule endpackage "
     "endprimitive endspecify endtable endtask enum event final for force forever fork function generate genvar highz0 highz1 "
     "if initial inout input integer join large localparam macromodule medium module nand negedge nmos nor not notif0 notif1 or "
     "output packed parameter pmos posedge primitive pull0 pull1 pulldown pullup rcmos ref release repeat return rnmos rpmos "
     "rtran rtranif0 rtranif1 scalared signed small specify specparam strength string strong0 strong1 struct table task tran "
     "tranif0 tranif1 type typedef unsigned var vectored void wait weak0 weak1 while xnor xor"sv, 
     "bit bits bitstoreal bitstoshortreal byte countdrivers display fclose fdisplay finish floor fmonitor fopen fstrobe fwrite "
     "getpattern history incsave int itor key list log logic longint monitor monitoroff monitoron nokey nolog printtimescale "
     "random readmemb readmemh real realtime realtobits reg reset reset_count reset_value restart rtoi save scale scope "
     "shortint shortreal shortrealtobits showscopes showvariables showvars sreadmemb sreadmemh stime stop strobe supply0 "
     "supply1 time timeformat tri tri0 tri1 triand trior trireg uwire wand wire wor write"sv, 0},
    {"Valve Data Format", "valve-data-format", "vdf vmf"sv, "//", "", "", "\"'", "", "", "", 0},
    {"VBA", "vba", "vba"sv, "'", "", "", "\"", "", 
     "AddressOf Alias And As Attribute Base Boolean ByRef ByVal Call Case Class Const Declare Dim Do Each Else ElseIf End Enum "
     "Erase Error Event Exit Explicit False For Friend Function Get GoSub GoTo If Implements In Is Let Lib Like Loop Me Mod "
     "Module New Next Not Nothing Null On Option Optional Or ParamArray Preserve Private Property Public RaiseEvent ReDim "
     "Resume Return Select Set Static Step Stop Sub Then To True Type Until Wend While With WithEvents Xor"sv, "", 0},
    {"VBScript", "vbscript", "vbs"sv, "'", "", "", "\"", "", 
     "byref byval call case class do each else elseif end erase execute exit for function getref global if let loop new next "
     "private public redim select set sub then wend while with"sv, 
     "abs array asc atn cbool cbyte ccur cdate cdbl chr cint clng cos createobject csng cstr date dateadd datediff datepart "
     "dateserial datevalue day debug dictionary drive drives err eval exp file files filesystemobject filter fix folder folders "
     "formatcurrency formatdatetime formatnumber formatpercent getlocale getobject hex hour instr instrrev int isarray isdate "
     "isempty isnull isnumeric isobject join lbound lcase left len loadpicture log ltrim match matches mid minute month "
     "monthname msgbox now oct randomize regexp replace rgb right rnd round rtrim scriptengine scriptenginebuildversion "
     "scriptenginemajorversion scriptengineminorversion second setlocale sgn space split sqr strcomp string strreverse "
     "submatches tan textstream time timer timeserial timevalue trim typename ubound ucase vartype weekday weekdayname year"sv, 1},
    {"VCL", "vcl", "vcl"sv, "//", "/*", "*/", "\"'", "", 
     "ban call elif else elsif hash_data if import include new regsub regsuball return rollback set synth synthetic unset"sv, "false true"sv, 0},
    {"Velocity Template Language", "velocity-template-language", "vtl"sv, "##", "#*", "*#", "\"'", "", "#break #define #else #elseif #end #evaluate #foreach #if #include #macro #parse #set #stop false true"sv, "", 0},
    {"Verse", "verse", "verse"sv, "#", "", "", "\"'", "", "alias and at break catch continue do else in is live not of or ref return then until var with yield"sv, "set"sv, 0},
    {"Veryl", "veryl", "veryl"sv, "//", "/*", "*/", "\"'", "", 
     "alias always_comb always_ff as assign bbool bind block break case clock clock_negedge clock_posedge connect const "
     "converse default else embed enum false final for function gen if if_reset import in include initial inout input inside "
     "inst interface lbool let logic lsb mixin modport module msb output outside p16 p32 p64 p8 package param proto pub repeat "
     "reset reset_active reset_async_high reset_async_low reset_inactive reset_sync_high reset_sync_low return rev same signed "
     "step struct switch tri true type union unsafe var"sv, "bit f32 f64 i16 i32 i64 i8 string u16 u32 u64 u8"sv, 0},
    {"Vespa Schema Definition", "vespa-schema-definition", "sd"sv, "//", "/*", "*/", "\"'", "", 
     "@input adjust-target alias annotation annotationreference approximate-threshold argmax argmin arity as ascending "
     "attribute avg bfloat16 bolding case cell_cast concat constant constants contextual cosine_similarity count "
     "create-if-nonexistent cutoff-factor cutoff-strategy default descending diag dictionary distance-metric diversity document "
     "document-summary documentid element-gap else enable-bit-vectors enable-bm25 enable-only-bit-vector euclidean_distance "
     "evaluation-point exact-terminator execution-mode expand explanation exploration-slack expression false fast-access "
     "fast-rank fast-search fast-search-map-field field fields fieldset file filter-first-exploration filter-first-threshold "
     "filter-threshold first-phase for_each for_each_field function global-phase gpu-device gram-size hnsw id if import in "
     "index indexing inherits inline input inputs interop-threads intraop-threads join keep-rank-count l1_normalize "
     "l2_normalize linguistics locale lower-bound macro map_subspaces match match-features match-phase matched-elements-only "
     "matmul max max-filter-coverage max-hits max-length max-links-per-node max-occurrences max-token-length median merge min "
     "min-groups min-hits-per-thread model multi-threaded-indexing mutable mutate normalizing num-search-partitions "
     "num-threads-per-search on-first-phase on-match on-second-phase on-summary onnx-model order output override paged "
     "post-filter-threshold prefetch-tensors prod profile properties query-command random range rank rank-features rank-profile "
     "rank-properties rank-score-drop-limit rank-type raw-as-base64-in-summary reduce reference remove-if-zero rename "
     "rerank-count schema search second-phase select-elements-by select_input significance softmax sort-features sorting source "
     "stemming stopword-limit strength strict struct struct-field sum summary summary-features summary-to switch tensor "
     "termwise-limit title total-keep-rank-count total-max-hits total-rerank-count true type unpack_bits upper-bound uri url "
     "use-model weakand weight weightedset xw_plus_b"sv, "array bool byte double float int int8 long map off on position predicate string tag"sv, 0},
    {"Vim script", "vim-script", "vim vimrc vmb /.exrc /.gvimrc /.nvimrc /.vimrc /_vimrc /gvimrc /nvimrc /vimrc"sv, "\"", "", "", "'", "", 
     "ab abbreviate abc abclear abs acos add al all am amenu an and anoremenu append appendbufline ar arga argadd argc argd "
     "argded argdedupe argdelete arge argedit argg argglobal argidx argl arglistid arglocal args argu argument argv as ascii "
     "asin assert_beeps assert_equal assert_equalfile assert_exception assert_fails assert_false assert_inrange assert_match "
     "assert_nobeep assert_notequal assert_notmatch assert_report assert_true atan atan2 augroup aun aunmenu autocmd "
     "autocmd_add autocmd_delete autocmd_get bN bNext ba bad badd ball balloon_gettext balloon_show balloon_split balt "
     "base64_decode base64_encode bd bdelete beval_bufnr beval_col beval_lnum beval_text beval_winid beval_winnr bf bfirst "
     "bindtextdomain bl blast blob2list blob2str bm bmodified bn bnext bp bprevious br brea break brewind browse browsedir "
     "bufadd bufexists buffer buffers buflisted bufload bufloaded bufname bufnr bufwinid bufwinnr bun bunload bw bwipeout "
     "byte2line byteidx byteidxcomp cN cNext cNf cNfile ca cabbrev cabc cabclear cabo cabove cad caddbuffer cadde caddexpr "
     "caddf caddfile caf cafter call catch cb cbe cbefore cbel cbelow cbo cbottom cbuffer cc ccl cclose ce ceil center cex "
     "cexpr cf cfile cfir cfirst cg cgetb cgetbuffer cgete cgetexpr cgetfile ch_canread ch_close ch_close_in ch_evalexpr "
     "ch_evalraw ch_getbufnr ch_getjob ch_info ch_listen ch_log ch_logfile ch_open ch_read ch_readblob ch_readraw ch_sendexpr "
     "ch_sendraw ch_setoptions ch_status changenr changes char char2nr charclass charcol charconvert_from charconvert_to "
     "charidx chdir che checkpath checkt checktime chi chistory cindent cl cla clast cle clearjumps clearmatches clip "
     "clipmethod clipproviders clipreset clist clo close cm cmap cmapc cmapclear cmdarg cmdbang cmdcomplete_info cme cmenu cn "
     "cnew cnewer cnext cnf cnfile cno cnorea cnoreabbrev cnoremap cnoreme cnoremenu col colder collate colo colornames "
     "colorscheme comc comclear command comp compiler complete complete_add complete_check complete_info completed_item con "
     "confirm const continue cope copen copy cos cosh count count1 cp cpf cpfile cprevious cq cquit cr crewind cs cscope "
     "cscope_connection cst cstag ctype cuna cunabbrev cunme cunmenu cursor cw cwindow debugbreak deepcopy def defc defcompile "
     "delel delep delete deletebufline deletel deletep deletl deletp dell delm delmarks delp dep di did_filetype dif diff "
     "diff_filler diff_hlID diffg diffget diffo diffoff diffp diffpatch diffpu diffput diffs diffsplit difft diffthis "
     "diffupdate dig digraph_get digraph_getlist digraph_set digraph_setlist digraphs disa disassemble display dj djump dl dli "
     "dlist dp dr drop ds dsearch dsp dsplit dying ea earlier echo echoraw echospace edit else elseif em emenu empty enddef "
     "endfo endfor endfunction endif endt endtry endw endwhile ene enew environ err_teapot errmsg errors escape eval event "
     "eventhandler ex exception executable execute exepath exi exists exists_compiled exit exiting exp expand expandcmd extend "
     "extendnew exu exusage false fcs_choice fcs_reason feedkeys file filecopy filereadable files filewritable filter fin fina "
     "finally find finddir findfile fini finish fir first fix fixdel flatten flattennew float2nr floor fmod fname fname_diff "
     "fname_in fname_new fname_out fnameescape fnamemodify fo fold foldc foldclose foldclosed foldclosedend folddashes foldend "
     "foldlevel foldo foldopen foldstart foldtext foldtextresult for foreach foreground fullcommand funcref function "
     "garbagecollect get getbgcolor getbufinfo getbufline getbufoneline getbufvar getcellpixels getcellwidths getchangelist "
     "getchar getcharmod getcharpos getcharsearch getcharstr getcmdcomplpat getcmdcompltype getcmdline getcmdpos getcmdprompt "
     "getcmdscreenpos getcmdtype getcmdwintype getcompletion getcompletiontype getcurpos getcursorcharpos getcwd getenv "
     "getfontname getfperm getfsize getftime getftype getimstatus getjumplist getline getloclist getmarklist getmatches "
     "getmousepos getmouseshape getpid getpos getqflist getreg getreginfo getregion getregionpos getregtype getscriptinfo "
     "getstacktrace gettabinfo gettabvar gettabwinvar gettagstack gettext getwininfo getwinpos getwinposx getwinposy getwinvar "
     "glob glob2regpat global globpath go goto gu gui gv gvim ha hardcopy has has_key haslocaldir hasmapto helpc helpclose "
     "helpf helpfind helpt helptags highlight histadd histdel histget histnr hlID hlexists hlget hlsearch hlset hostname ia "
     "iabbrev iabc iabclear iconv id if ij ijump il ilist im imap imapc imapclear ime imenu in indent index indexof ino inorea "
     "inoreabbrev inoremap inoreme inoremenu input inputdialog inputlist inputrestore inputsave inputsecret insert insertmode "
     "instanceof int interrupt intro invert ip iput is isabsolutepath isdirectory isearch isinf islocked isnan isp isplit items "
     "iuna iunabbrev iunme iunmenu job_getchannel job_info job_setoptions job_start job_status job_stop join js_decode "
     "js_encode json_decode json_encode ju jumps key keys keytrans lN lNext lNf lNfile la lab labove lad laddb laddbuffer "
     "laddexpr laddf laddfile laf lafter lang last lat later lb lbe lbefore lbel lbelow lbo lbottom lbuffer lc_time lcl lclose "
     "lcs lcscope le left len let lex lexpr lf lfile lfir lfirst lg lgetb lgetbuffer lgete lgetexpr lgetfile lhi lhistory "
     "libcall libcallnr line line2byte lispindent list list2blob list2str list2tuple listener_add listener_flush "
     "listener_remove ll lla llast lli llist lm lmak lmake lmap lmapc lmapclear ln lne lnew lnewer lnext lnf lnfile lnoremap "
     "lnum lo loadview localtime lockv lockvar log log10 lol lolder"sv, "", 2},
    {"Vim Snippet", "vim-snippet", "snip snippet snippets"sv, "#", "", "", "\"'", "", 
     "$VISUAL abbr alias clearsnippets context delete endglobal endsnippet extends global include options post_expand post_jump "
     "pre_expand priority snippet source version"sv, "", 0},
    {"Vim9 Script", "vim9-script", "vim9"sv, "#", "", "", "\"'", "", 
     "END abstract as augroup autocmd autocmd! autoload behave break buffer call catch channel class cmap cmapclear cnoremap "
     "color command command! compiler const continue cscope cunmap custom customlist def dir echo echoerr echomsg echon else "
     "elseif endclass enddef endenum endfor endif endinterface endtry endwhile enum environment eval event execute export "
     "expression false file file_in_path filetype final finally for function help highlight history if imap imapclear import in "
     "inoremap interface iunmap job lmap lmapclear lnoremap locale lunmap mapclear mapping menu nmap nmapclear nnoremap "
     "norecmap norecnoremap noreimap noreinoremap norelmap norelnoremap noremap norenmap norennoremap norenoremap noreomap "
     "noreonoremap noresmap noresnoremap noretmap noretnoremap norevmap norevnoremap norexmap norexnoremap normal nunmap omap "
     "omapclear onoremap ounmap packadd public return scripte scriptencoding shellcmd sign smap smapclear snoremap static "
     "sunmap syntax syntime tag tag_listfiles this throw tmap tmapclear tnoremap trim true try tunmap unmap user var vmap "
     "vmapclear vnoremap vunmap while xmap xmapclear xnoremap xunmap"sv, "any blob bool map number option string void"sv, 0},
    {"Visual Basic .NET", "visual-basic-net", "vb vbhtml"sv, "'", "", "", "\"", "", 
     "addhandler addressof aggregate alias and andalso ansi as ascending assembly async auto await binary by byref byval call "
     "case catch cbool cbyte cchar cdate cdbl cdec cint class clng cobj compare const continue cshort csng cstr ctype custom "
     "declare default delegate descending dim directcast disable distinct do each else elseif enable end endif enum equals "
     "erase error event exit explicit externalsource false finally for friend from function get gettype global gosub goto group "
     "handles if implements imports in inherits interface into is isnot iterator join key let lib like loop me mid mod module "
     "mustinherit mustoverride mybase myclass nameof namespace narrowing new next not notinheritable notoverridable of off on "
     "operator or order orelse out overloads overridable overrides paramarray partial preserve private property protected "
     "public raiseevent readonly redim region removehandler resume return select shadows shared single skip static step stop "
     "strict structure sub synclock take then throw to true try trycast typeof unicode until using variant wend when where "
     "while widening with withevents writeonly xor yield"sv, 
     "boolean byte char date decimal double integer long nothing object option optional sbyte set short string uinteger ulong "
     "ushort"sv, 1},
    {"WebAssembly Interface Type", "webassembly-interface-type", "wit"sv, "//", "/*", "*/", "\"'", "", 
     "as constructor default enum export flags func import include interface package record resource static type use variant "
     "with world"sv, "bool borrow char float32 float64 list option result s16 s32 s64 s8 string tuple u16 u32 u64 u8"sv, 0},
    {"WebIDL", "webidl", "webidl"sv, "//", "/*", "*/", "\"'", "", 
     "Infinity NaN attribute callback const creator deleter dictionary enum false getter implements inherit interface iterable "
     "jsonifier legacycaller maplike namespace null optional or partial readonly required serializer setlike setter static "
     "stringifier true typedef"sv, 
     "ArrayBuffer ByteString DOMException DOMString DataView Error Float32Array Float64Array FrozenArray Int16Array Int32Array "
     "Int8Array Promise RegExp USVString Uint16Array Uint32Array Uint8Array Uint8ClampedArray any boolean byte object octet "
     "sequence void"sv, 0},
    {"WebVTT", "webvtt", "vtt"sv, "NOTE", "", "", "\"'", "", "NOTE REGION STYLE WEBVTT auto center end left line-left line-right lr right rl start up"sv, "", 10},
    {"WESL", "wesl", "wesl"sv, "//", "/*", "*/", "\"'", "", "as import package private public super"sv, "", 0},
    {"Whiley", "whiley", "whiley"sv, "//", "/*", "*/", "\"'", "", 
     "all assert assume break case catch continue debug default do else ensures export fail false finite for function if import "
     "in is method native new no null package private protected public requires return skip some switch throw total true try "
     "where while"sv, "any bool byte i16 i32 i64 i8 int nat real toString u16 u32 u64 u8 uint void"sv, 0},
    {"wisp", "wisp", "wisp"sv, ";", "", "", "\"", "", "", "", 0},
    {"Witcher Script", "witcher-script", "ws"sv, "//", "/*", "*/", "\"'", "", 
     "NULL abstract autobind break case class const continue default editable else entry enum exec extends false final for hint "
     "if import in inlined latent name new out parent private protected public quest range return saved state statemachine "
     "struct super switch this timer true var while"sv, "array bool event float function int integer optional string theGame theInput thePlayer theSound"sv, 0},
    {"Wolfram Language", "wolfram-language", "mathematica cdf ma mt nb nbp wl wls"sv, "", "(*", "*)", "\"", "", 
     "$Aborted $ActivationKey $AllowDataUpdates $AllowInternet $AssertFunction $Assumptions $AudioInputDevices "
     "$AudioOutputDevices $BaseDirectory $BasePacletsDirectory $BatchInput $BatchOutput $ByteOrdering $CacheBaseDirectory "
     "$Canceled $CharacterEncoding $CharacterEncodings $CloudAccountName $CloudBase $CloudConnected $CloudCreditsAvailable "
     "$CloudEvaluation $CloudExpressionBase $CloudObjectNameFormat $CloudObjectURLType $CloudRootDirectory $CloudSymbolBase "
     "$CloudUserID $CloudUserUUID $CloudVersion $CommandLine $CompilationTarget $Context $ContextAliases $ContextPath "
     "$ControlActiveSetting $Cookies $CreationDate $CurrentLink $CurrentTask $DateStringFormat $DefaultAudioInputDevice "
     "$DefaultAudioOutputDevice $DefaultFrontEnd $DefaultImagingDevice $DefaultKernels $DefaultLocalBase $DefaultLocalKernel "
     "$Display $DisplayFunction $DistributedContexts $DynamicEvaluation $Echo $EmbedCodeEnvironments $EmbeddableServices "
     "$Epilog $EvaluationCloudBase $EvaluationCloudObject $EvaluationEnvironment $ExportFormats $Failed $FontFamilies $FrontEnd "
     "$FrontEndSession $GeoLocation $GeoLocationCity $GeoLocationCountry $GeoLocationSource $HomeDirectory $IgnoreEOF "
     "$ImageFormattingWidth $ImageResolution $ImagingDevice $ImagingDevices $ImportFormats $InitialDirectory $Input "
     "$InputFileName $InputStreamMethods $Inspector $InstallationDirectory $InterpreterTypes $IterationLimit $KernelCount "
     "$KernelID $Language $LibraryPath $LicenseExpirationDate $LicenseID $LicenseServer $Linked $LocalBase $LocalSymbolBase "
     "$MachineAddresses $MachineDomains $MachineEpsilon $MachineID $MachineName $MachinePrecision $MachineType "
     "$MaxExtraPrecision $MaxMachineNumber $MaxNumber $MaxPiecewiseCases $MaxPrecision $MaxRootDegree $MessageGroups "
     "$MessageList $MessagePrePrint $Messages $MinMachineNumber $MinNumber $MinPrecision $MobilePhone $ModuleNumber "
     "$NetworkConnected $NewMessage $NewSymbol $Notebooks $NumberMarks $OperatingSystem $Output $OutputSizeLimit "
     "$OutputStreamMethods $Packages $ParentLink $ParentProcessID $PasswordFile $Path $PathnameSeparator $PerformanceGoal "
     "$Permissions $PlotTheme $Printout3DPreviewer $ProcessID $ProcessorCount $ProcessorType $ProgressReporting "
     "$RandomGeneratorState $RecursionLimit $ReleaseNumber $RequesterAddress $RequesterCloudUserID $RequesterCloudUserUUID "
     "$RequesterWolframID $RequesterWolframUUID $RootDirectory $ScriptCommandLine $ScriptInputString $Services $SessionID "
     "$SharedFunctions $SharedVariables $SoundDisplayFunction $SynchronousEvaluation $System $SystemCharacterEncoding $SystemID "
     "$SystemShell $SystemTimeZone $SystemWordLength $TemplatePath $TemporaryDirectory $TimeUnit $TimeZone $TimeZoneEntity "
     "$TimedOut $UnitSystem $Urgent $UserAgentString $UserBaseDirectory $UserBasePacletsDirectory $UserDocumentsDirectory "
     "$UserURLBase $Username $Version $VersionNumber $WolframDocumentsDirectory $WolframID $WolframUUID Above "
     "AcceptanceThreshold AccuracyGoal ActiveStyle AddOnHelpPath AdjustmentBoxOptions After Algebraics Alignment AlignmentPoint "
     "All AllowGroupClose AllowInlineCells AllowLooseGrammar AllowReverseGroupClose AllowScriptLevelChange AllowVersionUpdate "
     "AllowedDimensions AllowedFrequencyRange AllowedHeads AlternativeHypothesis AltitudeMethod AmbiguityFunction "
     "AnatomySkinStyle AnchoredSearch AnimationDirection AnimationRate AnimationRepetitions AnimationRunTime AnimationRunning "
     "AnimationTimeIndex AnnotationRules Anonymous Antialiasing Appearance AppearanceElements AppearanceRules AspectRatio "
     "AssociationFormat Assumptions Asynchronous AttachedCell AudioChannelAssignment AudioEncoding AudioInputDevice AudioLabel "
     "AudioOutputDevice Authentication AutoAction AutoCopy AutoDelete AutoGeneratedPackage AutoIndent AutoItalicWords "
     "AutoMultiplicationSymbol AutoOpenNotebooks AutoOpenPalettes AutoOperatorRenderings AutoRemove AutoScroll AutoSpacing "
     "AutoloadPath Automatic AutorunSequencing Axes AxesEdge AxesLabel AxesOrigin AxesStyle Axis Back Background Backward "
     "BarOrigin BarSpacing BaseStyle Baseline BaselinePosition Before Below BinaryFormat Black Blue Bold Bookmarks "
     "BooleanStrings Booleans Bottom BoundaryStyle BoxBaselineShift BoxFormFormatTypes BoxFrame BoxMargins BoxRatios BoxStyle "
     "Boxed Boxes Brown BubbleScale BubbleSizes ButtonBoxOptions ButtonData ButtonFunction ButtonMinHeight ButtonSource "
     "ByteOrdering CalendarType CalloutMarker CalloutStyle CaptureRunning CaseOrdering Catalan CelestialSystem "
     "CellAutoOverwrite CellBaseline CellBracketOptions CellChangeTimes CellContext CellDingbat CellDingbatMargin "
     "CellDynamicExpression CellEditDuplicate CellEpilog CellEvaluationDuplicate CellEvaluationFunction CellEventActions "
     "CellFrame CellFrameColor CellFrameLabelMargins CellFrameLabels CellFrameMargins CellGrouping CellGroupingRules "
     "CellHorizontalScrolling CellID CellLabel CellLabelAutoDelete CellLabelMargins CellLabelPositioning CellLabelStyle "
     "CellLabelTemplate CellMargins CellOpen CellProlog CellSize CellStyle CellTags Center Character CharacterEncoding "
     "CharacterEncodingsPath ChartBaseStyle ChartElementFunction ChartElements ChartLabels ChartLayout ChartLegends ChartStyle "
     "ClassPriors ClickToCopyEnabled ClipPlanes ClipPlanesStyle ClipRange ClippingStyle ClosingAutoSave CloudBase "
     "CloudObjectNameFormat CloudObjectURLType CodeAssistOptions ColorCoverage ColorFunction ColorFunctionBinning "
     "ColorFunctionScaling ColorRules ColorSelectorSettings ColorSpace ColumnAlignments ColumnLines ColumnSpacings ColumnWidths "
     "ColumnsEqual CombinerFunction CommonDefaultFormatTypes CommunityBoundaryStyle CommunityLabels CommunityRegionStyle "
     "CompilationOptions CompilationTarget Compiled ComplexInfinity Complexes ComplexityFunction CompressionLevel "
     "ConfidenceLevel ConfidenceRange ConfidenceTransform ConfigurationPath Constant Constants ContentPadding ContentSelectable "
     "ContentSize ContinuousAction ContourLabels ContourShading ContourStyle Contours ControlPlacement ControlType "
     "ControllerLinking ControllerMethod ControllerPath ControlsRendering ConversionRules CookieFunction CoordinatesToolOptions "
     "CopyFunction Copyable CornerNeighbors CounterAssignments CounterFunction CounterIncrements CounterStyleMenuListing "
     "CreateCellID CriterionFunction Cubics CurveClosed Cyan Dashed DataRange DataReversed DatasetTheme DateFormat DateFunction "
     "DateGranularity DateReduction DateTicksFormat DayCountConvention DefaultAxesStyle DefaultBaseStyle DefaultBoxStyle "
     "DefaultDuplicateCellStyle DefaultDuration DefaultElement DefaultFaceGridsStyle DefaultFieldHintStyle "
     "DefaultFontProperties DefaultFormatType DefaultFrameStyle DefaultFrameTicksStyle DefaultGridLinesStyle "
     "DefaultInlineFormatType DefaultLabelStyle DefaultMenuStyle DefaultNaturalLanguage DefaultNewCellStyle "
     "DefaultNewInlineCellStyle DefaultNotebook DefaultOptions DefaultPrintPrecision DefaultStyleDefinitions DefaultTicksStyle "
     "DefaultTooltipStyle Degree Deinitialization Deletable DeleteContents DeletionWarning Delimiter DelimiterAutoMatching "
     "DelimiterFlashTime DelimiterMatching Delimiters DeliveryFunction DependentVariables Deployed DescriptorStateSpace "
     "DiacriticalPositioning DialogProlog DialogSymbols DigitBlock DigitCharacter DirectedEdges Direction DiscreteVariables "
     "DisplayAllSteps DisplayFunction DistanceFunction DistributedContexts Dithering Dividers DockedCell DockedCells DotDashed "
     "Dotted DynamicEvaluationTimeout DynamicModuleValues DynamicUpdating EclipseType EdgeCapacity EdgeCost EdgeLabelStyle "
     "EdgeLabels EdgeShapeFunction EdgeStyle EdgeValueRange EdgeValueSizes EdgeWeight EditCellTagsSettings Editable ElidedForms "
     "Enabled EndOfBuffer EndOfFile EndOfLine EndOfString Epilog EpilogFunction EscapeRadius EulerGamma Evaluatable "
     "EvaluationCompletionAction EvaluationElements EvaluationMonitor Evaluator EvaluatorNames EventLabels ExcludePods "
     "ExcludedContexts ExcludedForms ExcludedLines ExcludedPhysicalQuantities Exclusions ExclusionsStyle ExponentFunction "
     "ExponentPosition ExponentStep ExponentialFamily ExportAutoReplacements Expression ExpressionUUID Extension "
     "ExtentElementFunction ExtentMarkers ExtentSize ExternalOptions ExternalTypeSignature FaceGrids FaceGridsStyle "
     "FailureAction False FeatureNames FeatureTypes FeedbackSector FeedbackSectorStyle FeedbackType FieldCompletionFunction "
     "FieldHint FieldHintStyle FieldMasked FieldSize FileNameDialogSettings FileNameForms Filling FillingStyle FindSettings "
     "FitRegularization Flat FollowRedirects FontColor FontFamily FontProperties FontSize FontSlant FontSubstitutions "
     "FontTracking FontVariations FontWeight ForceVersionInstall FormBoxOptions FormLayoutFunction FormProtectionMethod "
     "FormatType FormatTypeAutoConvert Forward ForwardBackward FourierParameters FractionBoxOptions FractionLine Frame "
     "FrameBoxOptions FrameLabel FrameMargins FrameRate FrameStyle FrameTicks FrameTicksStyle Friday Front "
     "FrontEndDynamicExpression FrontEndEventActions Full FunctionSpace GapPenalty GaugeFaceElementFunction GaugeFaceStyle "
     "GaugeFrameElementFunction GaugeFrameSize GaugeFrameStyle GaugeLabels GaugeMarkers GaugeStyle GaussianIntegers General "
     "GenerateConditions GeneratedCell GeneratedDocumentBinding GeneratedParameters GeneratorDescription GeneratorHistoryLength "
     "GeneratorOutputType GeoArraySize GeoBackground GeoCenter GeoGridLines GeoGridLinesStyle GeoGridRange GeoGridRangePadding "
     "GeoLabels GeoLocation GeoModel GeoProjection GeoRange GeoRangePadding GeoResolution GeoScaleBar GeoServer "
     "GeoStylingImageFunction GeoZoomLevel Glaisher GoldenAngle GoldenRatio Gradient GraphHighlight GraphHighlightStyle "
     "GraphLayerStyle GraphLayers GraphLayout Gray Green GridCreationSettings GridDefaultElement GridFrame GridFrameMargins "
     "GridLines GridLinesStyle GroupActionBase GroupPageBreakWithin HeaderAlignment HeaderBackground HeaderDisplayFunction "
     "HeaderLines HeaderSize HeaderStyle Heads HelpBrowserSettings Here HexadecimalCharacter HiddenItems HoldAll "
     "HoldAllComplete HoldFirst HoldRest HolidayCalendar HyperlinkAction Hyphenation IconRules IgnoreCase IgnoreDiacritics "
     "IgnorePunctuation ImageCaptureFunction ImageFormattingWidth ImageLabels ImageLegends ImageMargins ImagePadding "
     "ImagePreviewFunction ImageRegion ImageResolution ImageSize ImageSizeAction ImageSizeMultipliers ImagingDevice "
     "ImportAutoReplacements ImportOptions IncludeConstantBasis IncludeDefinitions IncludeDirectories IncludeFileExtension "
     "IncludeGeneratorTasks IncludeInflections IncludeMetaInformation IncludePods IncludeQuantities IncludeSingularSolutions "
     "IncludeWindowTimes IncludedContexts Indeterminate IndeterminateThreshold Infinity InflationMethod InheritScope Inherited "
     "InitialSeeding Initialization InitializationCell InitializationCellWarning InputAliases InputAssumptions "
     "InputAutoReplacements"sv, "Byte Integer Number Real String"sv, 0},
    {"Wollok", "wollok", "wlk"sv, "//", "/*", "*/", "\"'", "", 
     "and catch class const constructor describe else false fixture if import inherits method mixin native new not null or "
     "override package program property return self super test throw true try var with"sv, "object"sv, 0},
    {"Wren", "wren", "wren"sv, "//", "/*", "*/", "\"'", "", 
     "as break class construct continue else false for foreign if import null return static super this true var while"sv, "", 0},
    {"X10", "x10", "x10"sv, "//", "/*", "*/", "\"'", "", 
     "abstract as assert async at ateach athome atomic break case catch class clocked continue def default do else extends "
     "false final finally finish for goto haszero here if implements import in instanceof interface isref native new null offer "
     "offers operator package private property protected public return self static struct super switch this throw throws "
     "transient true try type val var when while"sv, "d i o v"sv, 0},
    {"xBase", "xbase", "prg prw"sv, "//", "/*", "*/", "\"'", "", 
     "_alignment _asciicols _asciirows _assist _beautify _box _browser _builder _calcmem _calcvalue _cliptext _converter "
     "_coverage _curobj _dblclick _diarydate _dos _foxdoc _foxref _gallery _gengraph _genhtml _genmenu _genpd _genscrn _genxtab "
     "_getexpr _include _incseek _indent _lmargin _mac _menudesigner _mline _padvance _pageno _pagetotal _pbpage _pcolno "
     "_pcopies _pdriver _pdsetup _pecode _peject _pepage _plength _plineno _ploffset _ppitch _pquality _pretext _pscode "
     "_pspacing _pwait _reportbuilder _reportoutput _reportpreview _rmargin _samples _scctext _screen _shell _spellchk _startup "
     "_tabs _tally _taskpane _text _throttle _toolbox _tooltiptimeout _transport _triggerlevel _unix _vfp _windows _wizard "
     "_wrap accept append assist average blank browse calculate call cancel case change clear close compile continue count "
     "create dde declare delete dimension directory display do edit eject else endcase enddo endfor endif endprintjob endscan "
     "endtext erase exit export external filer find flush for function gather getexpr go goto help if import index input insert "
     "join keyboard label list load locate loop menu next note otherwise pack parameters printjob private procedure public quit "
     "read recall reindex release rename replace report resume retry return run runscript scan scatter scroll seek select set "
     "skip sort store sum suspend text total type unlock update use wait zap"sv, "this thisform thisformset"sv, 1},
    {"XCompose", "xcompose", "/.XCompose /XCompose /xcompose"sv, "#", "", "", "\"'", "", "Multi_key include"sv, "", 0},
    {"Xojo", "xojo", "xojo_code xojo_menu xojo_report xojo_script xojo_toolbar xojo_window"sv, "'", "", "", "\"", "", 
     "#else #elseif #endif #if #pragma and as call case catch cgfloat color const dim do downto else elseif end false finally "
     "for get if inherits invoke loop me mod new next nil not or ptr return self single static super then to true try until var "
     "wend while wstring"sv, "boolean double integer long set string"sv, 1},
    {"XQuery", "xquery", "xquery xq xql xqm xqy"sv, "", "(:", ":)", "\"'", "", 
     "as ascending at case collation count default descending div else encoding end except external following in inherit "
     "intersect into is mod namespace no-inherit no-preserve ordered preceding preserve return satisfies start strip then to "
     "union unordered when where with"sv, "", 0},
    {"Xtend", "xtend", "xtend"sv, "//", "/*", "*/", "\"'", "", 
     "AFTER BEFORE ELSE ELSEIF ENDFOR ENDIF FOR IF SEPARATOR abstract assert break case catch const continue def default do "
     "else enum extends false final finally for goto if implements instanceof native new null private protected public return "
     "static strictfp super switch synchronized this throw throws transient true try val var volatile while"sv, "boolean byte char double float int long short void"sv, 0},
    {"YANG", "yang", "yang"sv, "//", "/*", "*/", "\"'", "", 
     "action anydata anyxml argument augment base belongs-to bit case choice config contact container default description "
     "deviate deviation enum error-app-tag error-message extension feature fraction-digits grouping identity if-feature import "
     "include input key leaf leaf-list length list mandatory max-elements min-elements modifier module must namespace "
     "notification ordered-by organization output path pattern position prefix presence range reference refine require-instance "
     "revision revision-date rpc status submodule type typedef unique units uses value when yang-version yin-element"sv, "", 0},
    {"YARA", "yara", "yar yara"sv, "//", "/*", "*/", "\"'", "", "condition false global import include meta private rule strings true"sv, 
     "ascii at base64 base64wide contains defined endswith entrypoint filesize for fullword icontains iendswith iequals in "
     "int16 int16be int32 int32be int8 int8be istartswith matches nocase none of startswith them uint16 uint16be uint32 "
     "uint32be uint8 uint8be wide xor"sv, 0},
    {"YASnippet", "yasnippet", "yasnippet"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Yul", "yul", "yul"sv, "//", "/*", "*/", "\"'", "", 
     "abstract anonymous as assembly assert break calldata case catch code const constant constructor continue data default "
     "delete do else emit enum error event external fallback false for from function global hex if immutable import indexed "
     "internal is let mapping memory modifier mstruct new override payable private public pure receive require return returns "
     "revert solidity storage struct suicide switch throw true try type unchecked using var view virtual while"sv, "abi block blockhash bool days ether gasleft gwei hours minutes msg now object seconds string tx weeks wei"sv, 0},
    {"ZAP", "zap", "zap xzap"sv, ";", "", "", "\"", "", "", "", 0},
    {"Zeek", "zeek", "zeek bro"sv, "#", "", "", "\"'", "", 
     "F T add add_func break case const continue create_expire default delete delete_func deprecated else encrypt error_handler "
     "expire_func export fallthrough for global if local log mergeable next option optional persistent print priority "
     "raw_output read_expire redef return rotate_interval rotate_size schedule switch synchronized timeout type_column when "
     "while write_expire"sv, 
     "addr any bool count double enum event file function hook int interval pattern port record set string subnet table time "
     "vector"sv, 0},
    {"ZenScript", "zenscript", "zs"sv, "//", "/*", "*/", "\"'", "", 
     "abstract alias as break case catch class const continue default do else enum expand export extern false final finally for "
     "function get if immutable implements implicit import in instanceof interface internal is lock match new null override "
     "panic private protected public return sbyte static struct super switch throw throws true try ulong ushort val var variant "
     "virtual while zenClass zenConstructor"sv, "bool byte char double float int long set short string uint usize void"sv, 0},
    {"Zephir", "zephir", "zep"sv, "//", "/*", "*/", "\"'", "", 
     "abstract bool boolean break case catch char class const continue default delete do double echo else empty enum export "
     "extends false fetch final finally float for function goto if implements import in inline instanceof int interface isset "
     "let likely long loop namespace native new null private protected public readonly require return reverse self short static "
     "string switch this throw throws transient true try typeof uchar ulong undefined unlikely unset unsigned use var void "
     "volatile while with"sv, "Array Boolean Date _COOKIE _GET _POST _REQUEST _SERVER _SESSION count iterator range stdClass window"sv, 0},
    {"ZIL", "zil", "zil mud"sv, ";", "", "", "\"", "", 
     "ACTION ADJECTIVE ASSIGNED? CONTFCN DESC DESCFCN DOWN EAST ELSE FDESC FLAGS GENERIC IN LDESC LOC NE NW OUT SE SOUTH SW "
     "SYNONYM SYNTAX UNASSIGN UP WEST"sv, "APPLYTYPE CHTYPE DEFSTRUCT EVALTYPE NEWTYPE OBJECT PRIMTYPE PRINTTYPE SET TYPE TYPE? TYPEPRIM"sv, 0},
    {"Zimpl", "zimpl", "zimpl zmpl zpl"sv, "#", "", "", "\"'", "", 
     "and as binary check comment do else end forall if in integer max maximize min minimize not or param print prod read real "
     "set skip subto sum then use var with"sv, "", 0},
    {"Zmodel", "zmodel", "zmodel"sv, "//", "/*", "*/", "\"'", "", 
     "ContextType FieldReference Null TransitiveFieldReference Unsupported abstract attribute datasource enum extends false "
     "function generator import in model null plugin this true type view"sv, "Any BigInt Boolean Bytes DateTime Decimal Float Int Json Object String"sv, 0},
    {"Universal Scene Description", "universal-scene-description", "usda"sv, "#", "", "", "\"'", "", 
     "None add append asset bool class custom def delete double float inherits int over payload prepend references rel string "
     "token uniform variantSet variants varying"sv, "", 0},
    {"Sentinel", "sentinel", "sentinel"sv, "#", "/*", "*/", "\"'", "", 
     "all and any as contains else false filter for func if import in is main map matches not null or param return rule true "
     "undefined when"sv, "", 0},
    {"VHS Tape", "vhs-tape", "tape"sv, "#", "", "", "\"'", "", 
     "Alt Backspace Copy Ctrl Down Enter Env Escape Hide Left Output PageDown PageUp Paste Require Right Screenshot Set Shift "
     "Show Sleep Source Space Tab Type Up Wait"sv, "", 8},
    {"STEP", "step", "step stp ifc"sv, "", "/*", "*/", "\"'", "", "DATA ENDSEC FILE_DESCRIPTION FILE_NAME FILE_SCHEMA HEADER"sv, "", 0},
    {"Gettext Catalog", "gettext-catalog", "po pot"sv, "#", "", "", "\"", "", "msgctxt msgid msgid_plural msgstr"sv, "", 8},
    {"Arturo", "arturo", "art"sv, ";", "", "", "\"", "", "", "", 0},
    {"Bosque", "bosque", "bsq"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"FIDL", "fidl", "fidl"sv, "//", "", "", "\"'", "", 
     "ajar alias bits closed compose const enum error false flexible library open ordinal protocol resource service strict "
     "struct table true type union using"sv, "", 0},
    {"Flow9", "flow9", "flow"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"Gwion", "gwion", "gw"sv, "#!", "", "", "\"'", "", "", "", 0},
    {"Koto", "koto", "koto"sv, "#", "#-", "-#", "\"'", "", 
     "and async await break catch continue debug else export false finally for from if import in let loop match not null or "
     "return self then throw true try until while yield"sv, "", 0},
    {"LALRPOP", "lalrpop", "lalrpop"sv, "//", "/*", "*/", "\"'", "", "else enum extern grammar if match pub type use"sv, "", 0},
    {"Luna", "luna", "luna"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Nial", "nial", "ndf"sv, "#", "", "", "\"'", "", "", "", 0},
    {"PRQL", "prql", "prql"sv, "#", "", "", "\"'", "", "case false internal into let module null true type"sv, "bool float int int128 int16 int32 int64 int8 set text"sv, 0},
    {"Picat", "picat", "pi"sv, "%", "/*", "*/", "\"", "", "do else elseif end foreach if import in index module not private return table then while"sv, "", 0},
    {"QCL", "qcl", "qcl"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"RPG", "rpg", "rpg"sv, "*", "", "", "\"'", "", "", "", 2},
    {"Seed7", "seed7", "sd7 s7i"sv, "#", "(*", "*)", "\"", "", 
     "FALSE TRUE and array begin block case const do downto else elsif end enum exception for func if in include inout is local "
     "mod new not of or otherwise proc range rem repeat result return set step struct sub syntax system then to type until upto "
     "var when while"sv, "", 0},
    {"SNOBOL", "snobol", "sno"sv, "*", "", "", "\"'", "", "DEFINE END FRETURN INPUT OUTPUT RETURN"sv, "", 2},
    {"TTCN-3", "ttcn-3", "ttcn ttcn3 ttcnpp"sv, "//", "/*", "*/", "\"'", "", 
     "all altstep component const control do else enumerated execute external for from function if import module on port record "
     "return runs set signature system template testcase type union var while"sv, "", 0},
    {"Zen C", "zen-c", "zc"sv, "//", "/*", "*/", "\"'", "cpp", "", "", 0},
    {"ZoKrates", "zokrates", "zok"sv, "//", "/*", "*/", "\"'", "", "assert const def else export false field fn for from if import in mut private public return struct true type"sv, "", 0},
    {"Eighth", "eighth", "8th"sv, "\\\\", "(*", "*)", "\"", "", "", "", 0},
    {"Emojicode", "emojicode", "emojic"sv, "💭", "", "", "\"'", "", "", "", 8},
    {"JSLT", "jslt", "jslt"sv, "//", "", "", "\"'", "", "as def else false for if import let null true"sv, 
     "all any array boolean capture ceiling contains ends-with error fallback flatten floor format-time from-json get-key "
     "hash-int index-of is-array is-boolean is-decimal is-integer is-number is-object is-string join lowercase max min mod not "
     "now number parse-time parse-url random replace round sha256-hex size split starts-with string sum test to-json trim "
     "uppercase zip zip-with-index"sv, 0},
    {"Mlatu", "mlatu", "mlt"sv, "//", "", "", "\"'", "cpp", "", "", 0},
    {"Pest", "pest", "pest"sv, "//", "/*", "*/", "\"'", "", "ANY COMMENT DROP EOI PEEK POP PUSH SOI WHITESPACE"sv, "", 0},
    {"Poke", "poke", "pk"sv, "", "/*", "*/", "\"'", "", 
     "as assert break catch continue else for fun if in isa method raise return struct try type union unit until var while"sv, "", 0},
    {"PRACTICE", "practice", "cmm"sv, ";", "", "", "\"", "", "", "", 0},
    {"SIL", "sil", "sil"sv, "//", "/*", "*/", "\"'", "", 
     "address_to_pointer alloc_box alloc_existential_box alloc_global alloc_ref alloc_ref_dynamic alloc_stack "
     "alloc_value_buffer allocator apply assign autorelease_value bind_memory br break bridge_object_to_ref "
     "bridge_object_to_word builtin case checked_cast_addr_br checked_cast_br checked_cast_value_br class class_method cond_br "
     "cond_fail continue convert_function copy_addr copy_block dealloc_box dealloc_existential_box dealloc_partial_ref "
     "dealloc_ref dealloc_stack dealloc_value_buffer debug_value debug_value_addr default deinit_existential_addr "
     "deinit_existential_value destroy_addr destroyer do dynamic_method_br else enum enumelt existential_metatype extension "
     "fix_lifetime float_literal for func function_ref getter global_addr globalaccessor hidden hidden_external if import in "
     "index_addr index_raw_pointer init_block_storage_header init_enum_data_addr init_existential_addr "
     "init_existential_metatype init_existential_ref init_existential_value initializer inject_enum_addr integer_literal "
     "internal is_escaping_closure is_unique let load load_unowned load_weak mark_dependence mark_function_escape "
     "mark_uninitialized metatype objc objc_metatype_to_object objc_method objc_protocol objc_super_method "
     "objc_to_thick_metatype open_existential_addr open_existential_box open_existential_box_value open_existential_metatype "
     "open_existential_ref open_existential_value partial_apply pointer_to_address pointer_to_thin_function private "
     "project_block_storage project_box project_existential_box project_value_buffer protocol public public_external "
     "raw_pointer_to_ref ref_element_addr ref_to_bridge_object ref_to_raw_pointer ref_to_unmanaged ref_to_unowned release_value "
     "release_value_addr repeat retain_value retain_value_addr return select_enum select_enum_addr select_value "
     "set_deallocating setter shared sil sil_stage static store store_unowned store_weak string_literal strong_release "
     "strong_retain strong_retain_unowned struct struct_element_addr struct_extract super_method switch switch_enum "
     "switch_enum_addr switch_value thick_to_objc_metatype thin_function_to_pointer thin_to_thick_function throw thunk to "
     "try_apply tuple_element_addr tuple_extract typealias unchecked_addr_cast unchecked_bitwise_cast unchecked_enum_data "
     "unchecked_ref_bit_cast unchecked_ref_cast unchecked_ref_cast_addr unchecked_trivial_bit_cast unconditional_checked_cast "
     "unmanaged_to_ref unowned_release unowned_retain unowned_to_ref unreachable upcast value_metatype var where while "
     "witness_method"sv, "block canonical method raw thick thin tuple"sv, 0},
    {"Stratego", "stratego", "str"sv, "//", "/*", "*/", "\"'", "", 
     "all case constructors else end external fail id if imports in let module one otherwise overlays rec rules signature some "
     "sorts strategies switch then where with"sv, "", 0},
    {"Virgil", "virgil", "v3"sv, "//", "/*", "*/", "\"'", "", 
     "break case class component continue def default else enum export extends false for if import layout match new null "
     "packing private return super this true type var void while"sv, "", 0},
    {"Module Definition", "module-definition", "def"sv, ";", "", "", "\"", "", "BASE DATA EXPORTS HEAPSIZE LIBRARY NAME NONAME PRIVATE SECTIONS STACKSIZE STUB VERSION"sv, "", 0},
    {"Xcode Config", "xcode-config", "xcconfig"sv, "//", "", "", "\"'", "cpp", "", "", 0},
    {"Yarn Spinner", "yarn-spinner", "yarn"sv, "//", "", "", "\"'", "", "declare detour else elseif endenum endif enum false if jump once set stop true"sv, "", 8},
    {"Windows Resource Script", "windows-resource-script", "rc"sv, "//", "/*", "*/", "\"'", "", 
     "ACCELERATORS AUTO3STATE AUTOCHECKBOX AUTORADIOBUTTON BEGIN BITMAP BLOCK CAPTION CHARACTERISTICS CHECKBOX COMBOBOX CONTROL "
     "CTEXT CURSOR DEFPUSHBUTTON DIALOG DIALOGEX DISCARDABLE EDITTEXT END EXSTYLE FILEFLAGS FILEVERSION FONT GROUPBOX ICON "
     "LANGUAGE LISTBOX LTEXT MENU MENUITEM POPUP PRODUCTVERSION PUSHBUTTON RADIOBUTTON RCDATA RTEXT SEPARATOR STRINGTABLE STYLE "
     "VALUE VERSIONINFO"sv, "", 0},
    {"Softbridge Basic", "softbridge-basic", "sbl"sv, "'", "", "", "\"", "", "", "", 0},
    {"Structured Control Language", "structured-control-language", "scl s7dcl"sv, "//", "(*", "*)", "\"", "", 
     "AND BEGIN BY CASE CONST CONTINUE DO ELSE ELSIF END_CASE END_CONST END_DATA_BLOCK END_FOR END_FUNCTION END_FUNCTION_BLOCK "
     "END_IF END_ORGANIZATION_BLOCK END_REGION END_REPEAT END_STRUCT END_TYPE END_VAR END_WHILE EXIT FALSE FOR FUNCTION "
     "FUNCTION_BLOCK GOTO IF MOD NOT OF OR ORGANIZATION_BLOCK REGION REPEAT RETURN STRUCT THEN TO TRUE TYPE UNTIL VAR VAR_INPUT "
     "VAR_IN_OUT VAR_OUTPUT VAR_TEMP WHILE XOR"sv, "", 0},
    {"Cogent", "cogent", "cogent"sv, "--", "{-", "-}", "\"'", "", "False True all and complement else if in include let not put take then type"sv, "", 0},
    {"Phix", "phix", "exw"sv, "--", "/*", "*/", "\"'", "", 
     "abstract and break by case catch class const constant continue debug default do else elsedef elsif elsifdef end enum exit "
     "export extends fallthrough fallthru for forward function global if ifdef in include javascript javascript_semantics js "
     "let not nullable or private procedure profile profile_time public return safe_mode static struct switch then to trace try "
     "type type_check until warning while with without xor"sv, "", 0},
    {"Up", "up", "up"sv, "//", "", "", "\"'", "cpp", "", "", 0},
    {"Txtar", "txtar", "txtar"sv, "", "", "", "\"'", "", "", "", 8},
    {"Hex0", "hex0", "hex0 hex1 hex2"sv, "#", "", "", "\"'", "", "", "", 0},
    {"Dust", "dust", "dust"sv, "", "{!", "!}", "\"'", "", "default eq gt gte if lt lte math ne select sep"sv, "", 1},
    {"Thrift", "thrift", "thrift"sv, "//", "/*", "*/", "\"'", "", 
     "const cpp_include enum exception extends false include namespace oneway php_namespace required senum service struct "
     "throws true typedef union xsd_all xsd_namespace xsd_nillable xsd_optional"sv, "binary bool byte double i16 i32 i64 optional string"sv, 4},
    {"Haxe", "haxe", "hx"sv, "//", "/*", "*/", "\"'", "", 
     "$type @default @event __addressOf__ __as__ __call__ __checked__ __cpp__ __cs__ __define_feature__ __delete__ __feature__ "
     "__field__ __fixed__ __foreach__ __forin__ __global__ __has_next__ __hkeys__ __in__ __instanceof__ __int__ __is__ __java__ "
     "__js__ __keys__ __lock__ __lua__ __lua_table__ __new__ __php__ __physeq__ __prefix__ __ptr__ __resources__ __rethrow__ "
     "__set__ __setfield__ __sizeof__ __strict_eq__ __strict_neq__ __this__ __type__ __typeof__ __unprotect__ __unsafe__ "
     "__valueOf__ __var__ __vector__ __vmem_get__ __vmem_set__ __vmem_sign__ abstract as break case cast catch class continue "
     "default do dynamic else elseif end enum error extends extern false final for from function get here if implements import "
     "in inline interface is macro new null operator overload override package private public return static super switch this "
     "throw to trace true try typedef untyped using var while"sv, 
     "Any Array ArrayAccess Bool Class Date DateTools Dynamic EReg Enum EnumValue Float IMap Int IntIterator Iterable Iterator "
     "KeyValueIterable KeyValueIterator Lambda List ListIterator ListNode Map Math Null Reflect Single Std String StringBuf "
     "StringTools Sys Type UInt UnicodeString ValueType Void Xml XmlType never set"sv, 4},
    {"Jsonnet", "jsonnet", "jsonnet libsonnet"sv, "//", "/*", "*/", "\"'", "", "assert else error false for function if import importstr in local null self super tailstrict then true"sv, "", 4},
    {"CUE", "cue", "cue"sv, "//", "", "", "\"'", "", "__self else fallback false for func if import in let null otherwise package self true try"sv, 
     "bool bytes float float32 float64 int int128 int16 int32 int64 int8 number rune string uint uint128 uint16 uint32 uint64 "
     "uint8"sv, 4},
    {"Prisma", "prisma", "prisma"sv, "//", "", "", "\"'", "", "capabilities datasource enum false generator mixin model namespace true type types view"sv, "BigInt Boolean Bytes DateTime Decimal Float Int Json String"sv, 4},
    {"KDL", "kdl", "kdl"sv, "//", "/*", "*/", "\"", "", "#false #inf #nan #null #true"sv, "", 4},
    {"Carbon", "carbon", "carbon"sv, "//", "", "", "\"'", "", 
     "Self abstract adapt addr alias and as auto base break case choice class constraint continue default else export extend "
     "false final fn for forall friend if impl impls import in interface let library like match namespace not observe or "
     "override package partial private protected require return returned self template then true type var virtual where while"sv, "", 4},
    {"Gomod", "gomod", "/go.mod /go.work"sv, "//", "", "", "\"'", "", "exclude go godebug ignore module replace require retract tool toolchain"sv, "", 4},
    {"SystemVerilog", "verilog", "v sv svh"sv, "//", "/*", "*/", "\"", "", 
     "alias always always_comb always_ff always_latch and assert assign assume automatic before begin bind bins binsof break "
     "case casex casez cell chandle class clocking config const constraint context continue cover covergroup coverpoint cross "
     "deassign default defparam design disable dist do edge else end endcase endchecker endclass endclocking endconfig "
     "endfunction endgenerate endgroup endinterface endmodule endpackage endprimitive endprogram endproperty endsequence "
     "endspecify endtable endtask enum event expect export extends extern final first_match for force foreach forever fork "
     "forkjoin function generate if iff ifnone ignore_bins illegal_bins implements import incdir initial inside instance "
     "interface intersect join join_any join_none liblist library local localparam macromodule matches modport module negedge "
     "new noshowcancelled null or package packed parameter posedge primitive priority program property protected pulldown "
     "pullup pulsestyle_ondetect pulsestyle_onevent pure randcase randsequence ref release repeat restrict return scalared "
     "sequence showcancelled signed solve specify specparam srandom static struct super supply0 supply1 table tagged task this "
     "throughout timeprecision timeunit tri tri0 tri1 triand triggered trior trireg type typedef union unique unique0 unsigned "
     "use uwire var vectored virtual wait wait_order wand while wildcard wire with within wor"sv, 
     "buf bufif0 bufif1 cmos inout input nand nmos nor not notif0 notif1 option output pmos rcmos rnmos rpmos rtran rtranif0 "
     "rtranif1 std tran tranif0 tranif1 xnor xor"sv, 4},
    {"Bicep", "bicep", "bicep"sv, "//", "/*", "*/", "'", "", 
     "as assert existing extends extension false for func if import in metadata module null output param resource targetScope "
     "true type using var with"sv, "", 4},
    {"Pkl", "pkl", "pkl"sv, "//", "/*", "*/", "\"", "", 
     "abstract amends as class const else extends external fixed for function hidden if import in is let local module new open "
     "out outer read read? super this throw trace typealias when"sv, "never unknown"sv, 4},
    {"Hare", "hare", "ha"sv, "//", "", "", "\"'`", "", 
     "@fini @init @packed @symbol @test @threadlocal @undefined abort align alloc append as assert break case const continue "
     "def defer delete else enum export false fn for free if insert is len let match null nullable offset return static struct "
     "switch true type union use vaarg vaend vastart yield"sv, "bool done f32 f64 i16 i32 i64 i8 int never nomem opaque rune size str u16 u32 u64 u8 uint uintptr valist void"sv, 4},
    {"ReScript", "rescript", "res resi"sv, "//", "/*", "*/", "\"'`", "", 
     "and as assert async await catch constraint downto else exception external false for if in include lazy let module mutable "
     "of open private rec switch to true try type when while with"sv, "dict list"sv, 4},
    {"Reason", "reason", "re rei"sv, "//", "/*", "*/", "\"", "", 
     "and as assert caml class constraint decr else exception external failwith false for fprintf fun if ignore in include incr "
     "inherit land lazy let lor lsl lsr lxor method mod module mutable new nonrec not of open printf private raise rec ref "
     "switch to true try type val when while with"sv, "", 4},
    {"Move", "move", "move"sv, "//", "/*", "*/", "\"", "", 
     "Self abort aborts_if acquires apply as break const continue copy define else ensures entry enum extend false friend fun "
     "global has if include invariant let loop macro match modifies module move mut native pack package phantom pragma public "
     "requires return schema script spec struct true unpack use while"sv, "address bool drop i128 i16 i256 i32 i64 i8 key num range signer store u128 u16 u256 u32 u64 u8 vector"sv, 4},
    {"Cairo", "cairo", "cairo"sv, "//", "", "", "\"'", "", 
     "abs alloc_locals and ap as assert call cast codeoffset const dw else felt fp from func if import jmp let local namespace "
     "new nondet rel ret return static_assert struct tempvar using with with_attr"sv, "", 4},
    {"Circom", "circom", "circom"sv, "//", "/*", "*/", "\"", "", 
     "ATTRIBUTE_NODE CDATA_SECTION_NODE COMMENT_NODE DOCUMENT_FRAGMENT_NODE DOCUMENT_NODE DOCUMENT_TYPE_NODE DOMSTRING_SIZE_ERR "
     "ELEMENT_NODE ENTITY_NODE ENTITY_REFERENCE_NODE HIERARCHY_REQUEST_ERR INDEX_SIZE_ERR INUSE_ATTRIBUTE_ERR "
     "INVALID_CHARACTER_ERR Infinity LN10 LN2 LOG10E LOG2E MAX_VALUE MIN_VALUE NEGATIVE_INFINITY NOTATION_NODE NOT_FOUND_ERR "
     "NOT_SUPPORTED_ERR NO_DATA_ALLOWED_ERR NaN PI POSITIVE_INFINITY SQRT1_2 SQRT2 TEXT_NODE URL URLUnencoded "
     "WRONG_DOCUMENT_ERR XMLDocument XSLDocument _content aLink aLinkcolor abbr above accept acceptCharset accessKey action "
     "align all alt anchors appCodeName appCore appMinorVersion appName appVersion applets archive areas arguments arity "
     "attributes availHeight availLeft availTop availWidth axis background backgroundColor backgroundImage below bgColor body "
     "border borderBottomWidth borderColor borderLeftWidth borderRightWidth borderStyle borderTopWidth borderWidth bottom break "
     "bufferDepth callee caller caption case catch cellPadding cellSpacing cells ch chOff characterSet charset checked "
     "childNodes cite class className classes clear clientInformation clip clipboardData closed code codeBase codeType colSpan "
     "color colorDepth cols compact complete component components const constructor content continue controllers cookie "
     "cookieEnabled coords cpuClass crypto current data debugger declare default defaultCharset defaultChecked defaultSelected "
     "defaultStatus defaultValue defaultView defer delete description dialogArguments dialogHeight dialogLeft dialogTop "
     "dialogWidth dir directories disabled display do doctype documentElement domain elements else embeds enabledPlugin "
     "encoding enctype entities enum event expando export extends external face false fgColor filename final finally firstChild "
     "fontFamily fontSize fontWeight for form formName forms frame frameBorder frameElement frames function global goto "
     "hasFocus hash headers height history host hostname href hreflang hspace htmlFor httpEquiv id ids if ignoreCase images "
     "implementation implements import in include index innerHeight innerWidth input instanceof interface isMap label lang "
     "language lastChild lastIndex lastMatch lastModified lastParen layerX layers left leftContext length lineHeight link "
     "linkColor links listStyleType localName location locationbar longDesc lowSrc lowsrc marginBottom marginHeight marginLeft "
     "marginRight marginTop marginWidth maxLength media menubar method mimeTypes multiline multiple name nameProp namespaceURI "
     "namespaces native new next nextSibling noHref noResize noShade noWrap nodeName nodeType nodeValue notationName notations "
     "null offscreenBuffering onLine onreadystatechange opener opsProfile options oscpu outerHeight outerWidth output "
     "ownerDocument package paddingBottom paddingLeft paddingRight paddingTop pageX pageXOffset pageY pageYOffset parent "
     "parentLayer parentNode parentWindow pathname personalbar pixelDepth pkcs11 platform plugins port prefix previous "
     "previousSibling private product productSub profile prompt prompter protected protocol prototype public publicId readOnly "
     "readyState referrer rel responseText responseXML return rev right rightContext rowIndex rowSpan rows rules scheme scope "
     "screenLeft screenTop screenX screenY scripts scrollbars scrolling sectionRowIndex security securityPolicy selected "
     "selectedIndex selection self shape siblingAbove siblingBelow signal source specified src standby start static status "
     "statusText statusbar style styleSheets suffixes summary super switch synchronized systemId systemLanguage tBodies tFoot "
     "tHead tagName tags target template tenplate textAlign textDecoration textIndent textTransform this throw throws title "
     "toolbar top transient true try type typeof undefined uniqueID updateInterval useMap userAgent userLanguage userProfile "
     "vAlign vLink vLinkcolor value valueType var vendor vendorSub version visibility volatile vspace while whiteSpace width "
     "with zIndex"sv, 
     "Anchor Applet Area Array Boolean Button Checkbox Date FileUpload Form Frame Function Hidden History Image JavaArray "
     "JavaClass JavaObject JavaPackage Layer Link Location Math MimeType Number Object Option Packages Password Plugin Promise "
     "Radio RegExp Reset Select String Style Submit Text Textarea XMLHttpRequest boolean byte char console dateTime document "
     "double float int java long navigator netscape object screen short size sun text void window"sv, 4},
    {"Noir", "noir", "nr"sv, "//", "/*", "*/", "\"", "", 
     "as break comptime continue crate else enum false fn for global if impl in let loop match mod mut pub quote self struct "
     "trait true type unconstrained unsafe use while"sv, "Field bool field str"sv, 4},
    {"Slint", "slint", "slint"sv, "//", "/*", "*/", "\"", "", 
     "aliceblue animate antiquewhite aqua aquamarine as azure beige bisque black blanchedalmond blue blueviolet brown burlywood "
     "cadetblue callback changed chartreuse chocolate component coral cornflowerblue cornsilk crimson cyan darkblue darkcyan "
     "darkgoldenrod darkgray darkgreen darkgrey darkkhaki darkmagenta darkolivegreen darkorange darkorchid darkred darksalmon "
     "darkseagreen darkslateblue darkslategray darkslategrey darkturquoise darkviolet deeppink deepskyblue delay dimgray "
     "dimgrey direction dodgerblue duration easing else enum export false firebrick floralwhite for forestgreen from fuchsia "
     "function gainsboro ghostwhite global gold goldenrod gray green greenyellow grey honeydew hotpink if import in in-out "
     "indianred indigo inherits iteration-count ivory khaki lavender lavenderblush lawngreen lemonchiffon lightblue lightcoral "
     "lightcyan lightgoldenrodyellow lightgray lightgreen lightgrey lightpink lightsalmon lightseagreen lightskyblue "
     "lightslategray lightslategrey lightsteelblue lightyellow lime limegreen linen magenta maroon mediumaquamarine mediumblue "
     "mediumorchid mediumpurple mediumseagreen mediumslateblue mediumspringgreen mediumturquoise mediumvioletred midnightblue "
     "mintcream mistyrose moccasin navajowhite navy oldlace olive olivedrab orange orangered orchid out palegoldenrod palegreen "
     "paleturquoise palevioletred papayawhip parent peachpuff peru pink plum powderblue private property public pure purple "
     "rebeccapurple red return root rosybrown royalblue saddlebrown salmon sandybrown seagreen seashell self sienna silver "
     "skyblue slateblue slategray slategrey snow springgreen states steelblue struct tan teal thistle tomato transitions "
     "transparent true turquoise violet wheat when white whitesmoke yellow yellowgreen"sv, "Colors"sv, 4},
    {"Smithy", "smithy", "smithy"sv, "//", "", "", "\"", "", 
     "apply bigDecimal bigInteger document enum false for hex intEnum metadata namespace null operation re resource service "
     "structure true union use with"sv, "blob boolean byte double float integer list long map set short string timestamp"sv, 4},
    {"Flatbuffers", "flatbuffers", "fbs"sv, "//", "/*", "*/", "\"", "", 
     "attribute enum false file_extension file_identifier include namespace null root_type rpc_service struct table true union"sv, "", 4},
    {"Avro IDL", "avro", "avdl"sv, "//", "/*", "*/", "\"", "", 
     "@aliases @extends @import @namespace @order enum error false idl import null oneway protocol record schema throws true "
     "union"sv, "array boolean bytes date decimal double fixed float int long map string time_ms timestamp_ms uint uuid void"sv, 4},
    {"LLVM TableGen", "tablegen", "td"sv, "//", "/*", "*/", "\"", "", 
     "#define #else #endif #ifdef #ifndef assert class def defm defset defvar else false field foreach if in include let "
     "multiclass then true"sv, "bit bits code dag int list string"sv, 4},
    {"Koka", "koka", "kk"sv, "//", "/*", "*/", "\"", "", 
     "abstract alias ambient as break co con continue cs ctx effect elif else exists expr extern fbip finally fip fn forall fun "
     "function handle handler hole if iff import in infix infixl infixr initially inject inline interface is js lazy mask match "
     "module named noinline pub rcontext rec resume resume-shallow return some struct tail then type unsafe val var when where "
     "with"sv, "self"sv, 4},
    {"Pony", "pony", "pony"sv, "//", "/*", "*/", "\"", "", 
     "actor addressof and as be box break class compile_error compile_intrinsic consume continue delegate digestof do else "
     "elseif embed end error false for fun if ifdef in interface is isnt iso lambda let match new not or primitive recover ref "
     "repeat return struct tag then this trait trn true try type until use val var where while with xor"sv, "object"sv, 4},
    {"Chapel", "chapel", "chpl"sv, "//", "/*", "*/", "\"'", "", 
     "__primitive align as atomic begin borrowed break by catch class cobegin coforall complex config const continue defer "
     "deinit delete dmap dmapped do domain else enum except export extern false for forall foreach forwarding if imag "
     "implements import in include index init inline inout interface iter label lambda let lifetime local locale manage module "
     "new nil noinit none on only opaque operator otherwise out override owned param postinit pragma private proc prototype "
     "public range record reduce ref require return scan select serial shared sparse subdomain super sync then these this throw "
     "throws true try type union unmanaged use var when where while with yield zip"sv, "bool bytes int nothing real string tuple uint void"sv, 4},
    {"Ballerina", "ballerina", "bal"sv, "//", "", "", "\"'`", "", 
     "abstract annotation as ascending base16 base64 break but by check checkpanic class client collect commit configurable "
     "conflict const continue default deprecated descending distinct do documentation else enum equals error external fail "
     "false field final flush foreach fork from function future gc group handle if import in is isolated join key let limit "
     "listener lock match module natural new null on order outer panic parameter private public readonly record remote resource "
     "retry return returns rollback sc select self service source start stream table this transaction transactional trap true "
     "type typedesc typeof var variable version wait where while worker xmlns"sv, "any anydata boolean byte decimal float int json map never object re string xml"sv, 4},
    {"Apex", "apex", "apex trigger"sv, "//", "/*", "*/", "\"'", "", 
     "ABOVE AND ASC AT DESC FROM HAVING IN LAST_90_DAYS LAST_FISCAL_QUARTER LAST_FISCAL_YEAR LAST_MONTH LAST_N_DAYS "
     "LAST_N_FISCAL_QUARTERS LAST_N_FISCAL_YEARS LAST_N_MONTHS LAST_N_QUARTERS LAST_N_WEEKS LAST_N_YEARS LAST_QUARTER LAST_WEEK "
     "LAST_YEAR LIKE LIMIT NEXT_90_DAYS NEXT_FISCAL_QUARTER NEXT_FISCAL_YEAR NEXT_MONTH NEXT_N_DAYS NEXT_N_FISCAL_QUARTERS "
     "NEXT_N_FISCAL_YEARS NEXT_N_MONTHS NEXT_N_QUARTERS NEXT_N_WEEKS NEXT_N_YEARS NEXT_QUARTER NEXT_WEEK NEXT_YEAR NOT NULLS "
     "OFFSET OR ORDER SELECT THIS_FISCAL_QUARTER THIS_FISCAL_YEAR THIS_MONTH THIS_QUARTER THIS_WEEK THIS_YEAR TODAY TOMORROW "
     "TYPEOF WHERE WITH YESTERDAY abstract after before break case catch class continue default delete do else enum extends "
     "false final finally for get global goto if implements insert interface merge new null on override private protected "
     "public return static switch this throw transient trigger true try undelete update upsert virtual when while"sv, 
     "ApexPages Blob Boolean DMLException Database Date Datetime Decimal Double Exception ID Id Integer Long Object "
     "PageReference SObject Savepoint SchedulableContext Schema String System Test Time Trigger byte isAfter isBefore isDelete "
     "isExecuting isInsert isUndelete isUpdate newMap old oldMap set size void"sv, 4},
    {"ActionScript", "actionscript", "as"sv, "//", "/*", "*/", "\"'", "", 
     "@copy @default @eventType @exampleText @includeExample @inheritDoc @internal Infinity NaN abstract arguments as break "
     "case catch class const continue default delete do dynamic each else extends false final finally for function get if "
     "implements import in include instanceof interface internal is namespace native new null override package private "
     "protected public return static super switch this throw to true try typeof undefined use var while with"sv, 
     "ArgumentError Array Boolean Class Date DefinitionError Error EvalError Function InternalError JSON Math Namespace Number "
     "Object QName RangeError ReferenceError RegExp SecurityError String SyntaxError TypeError URIError Vector VerifyError XML "
     "XMLList int set uint"sv, 4},
    {"Cypher", "cypher", "cypher"sv, "//", "/*", "*/", "\"'`", "", 
     "and as asc call case create delete desc distinct else end false fieldterminator foreach from has headers in is limit "
     "match merge not null or remove return skip start then true union unwind when where with xor yield"sv, "node rel relationship set"sv, 5},
    {"Graphviz (DOT)", "dot", "dot gv"sv, "//", "/*", "*/", "\"", "", 
     "URL arrowhead arrowsize arrowtail bgcolor bottomlabel center clusterrank color comment compound concentrate constraint "
     "decorate digraph dir distortion edge fillcolor fixedsize fontcolor fontname fontpath fontsize graph group headURL "
     "headlabel headport height label labelangle labelcolor labeldistance labelfloat labelfontname labelfontsize labeljust "
     "labelloc layer layers lhead ltail margin mclimit minlen node nodesep nslimit nslimit1 ordering orientation page pagedir "
     "peripheries quantum rank rankdir ranksep ratio regular remincross rotate samehead sametail samplepoints searchsize shape "
     "shapefile sides skew splines strict style subgraph tailURL taillabel tailport toplabel weight width"sv, "size"sv, 4},
    {"Just", "just", "just /justfile /Justfile /.justfile"sv, "#", "", "", "\"'`", "", 
     "@_ BG_BLACK BG_BLUE BG_CYAN BG_GREEN BG_MAGENTA BG_RED BG_WHITE BG_YELLOW BLACK BLUE BOLD CLEAR CYAN GREEN HEX HEXLOWER "
     "HEXUPPER HIDE INVERT ITALIC MAGENTA NORMAL PATH_SEP PATH_VAR_SEP RED STRIKETHROUGH UNDERLINE WHITE YELLOW alias else "
     "export false if import mod true unexport"sv, "set"sv, 12},
    {"Meson", "meson", "/meson.build /meson_options.txt /meson.options"sv, "#", "", "", "\"'", "", "and break continue elif else endforeach endif false foreach if in not or true"sv, "", 4},
    {"CoffeeScript", "coffeescript", "coffee"sv, "#", "###", "###", "\"'`", "", 
     "Infinity NaN __bind __extends __hasProp __indexOf __slice and arguments as async await break by case catch class const "
     "continue debugger default delete do else enum export extends false finally for from function if implements import in "
     "instanceof interface is isnt let loop native new no not null of off on or package private protected public return static "
     "super switch then this throw true try typeof undefined unless until using var when while with yes yield"sv, 
     "Array ArrayBuffer Blob Boolean Date Function Int16Array Int32Array Int64Array Int8Array Map Math Number Object Proxy "
     "RegExp Set String Uint16Array Uint32Array Uint64Array Uint8Array WeakMap XMLHttpRequest console document void window"sv, 4},
    {"Nushell", "nushell", "nu"sv, "#", "", "", "\"'`", "", 
     "$env $in $nu alias and bit-and bit-or bit-shl bit-shr bit-xor break catch continue def def-env else ends-with err false "
     "finally for has if in let like loop match mod mut newer-than not not-ends-with not-has not-in not-like not-starts-with "
     "null older-than or out return starts-with true try use while xor"sv, "list oneof record table"sv, 4},
    {"Tcl", "tcl", "tcl"sv, "#", "", "", "\"", "", 
     "SafeBase Tcl after append apply auto_execok auto_import auto_load auto_mkindex auto_mkindex_old auto_qualify auto_reset "
     "bgerror binary break callback catch cd chan classvariable clock close concat const continue coroinject coroprobe "
     "coroutine dde default else elseif encoding eof error eval exec exit expr fblocked fconfigure fcopy file fileevent "
     "filename flush for foreach foreachLine format fpclassify gets glob global history http if incr info interp join lappend "
     "lassign ledit library lindex link linsert llength lmap load lpop lrange lremove lrepeat lreplace lreverse lsearch lseq "
     "lset lsort mathfunc mathop memory msgcat my myclass mymethod namespace next nextto open package parray pid pkg_mkIndex "
     "platform proc puts pwd re_syntax read readFile refchan regexp registry regsub rename resource return safe scan seek self "
     "socket source split subst switch tailcall tcl_endOfWord tcl_findLibrary tcl_startOfNextWord tcl_startOfPreviousWord "
     "tcl_wordBreakAfter tcl_wordBreakBefore tcltest tclvars tell then throw timerate tm trace try unload unset update uplevel "
     "upvar variable vwait while writeFile yield yieldto zipfs zlib"sv, "array list set string time unknown"sv, 12},
    {"Awk", "awk", "awk"sv, "#", "", "", "\"", "", 
     "ARGC ARGIND ARGV BEGIN BEGINFILE CONVFMT END ENDFILE ENVIRON ERRNO FIELDWIDTHS FILENAME FNR FS IGNORECASE NF NR OFMT OFS "
     "ORS RLENGTH RS RSTART RT SUBSEP break close continue delete do else exit fflush for func function getline if in next "
     "nextfile print printf return system while"sv, "", 12},
    {"Cap'n Proto", "capnp", "capnp"sv, "#", "", "", "\"", "", 
     "annotation as const enum extends false fixed from group import in interface of on struct true union using with"sv, 
     "AnyPointer AnyStruct Bool Capability Data Float32 Float64 Int16 Int32 Int64 Int8 List Text UInt16 UInt32 UInt64 UInt8 "
     "Void void"sv, 4},
    {"Ninja", "ninja", "ninja"sv, "#", "", "", "\"", "", "build command default include phony pool rule subninja"sv, "", 12},
    {"jq", "jq", "jq"sv, "#", "", "", "\"", "", 
     "and as break catch def elif else empty end false foreach if import include label module null or reduce then true try"sv, "", 4},
    {"Open Policy Agent", "rego", "rego"sv, "#", "", "", "\"'`", "", "and as contains data default else every false if import in input not null or package some true with"sv, "", 4},
    {"Puppet", "puppet", "pp"sv, "#", "", "", "\"'", "", 
     "absent case class contain default define directory else elsif false file function if import include inherits node plan "
     "present require running stopped true undef unless"sv, "", 4},
    {"WDL", "wdl", "wdl"sv, "#", "", "", "\"'", "", 
     "after alias as call case command do done else enum env esac false fi for hints if import in input inputs left meta null "
     "output outputs parameter_meta requirements right runtime scatter select struct task then true until version while "
     "workflow"sv, "Array Boolean Directory File Float Int Map None Object Pair String object"sv, 4},
    {"Roc", "roc", "roc"sv, "#", "", "", "\"", "", 
     "and app as break crash dbg else expect exposes exposing for for! generates has hosted if implements import imports in "
     "interface match module or package packages platform provides requires return targets var where while with"sv, "dec f32 f64 i128 i16 i32 i64 i8 u128 u16 u32 u64 u8"sv, 4},
    {"Janet", "janet", "janet"sv, "#", "", "", "\"", "", 
     "abstract? accumulate accumulate2 all all-bindings all-dynamics and any? apply array? asm assert bad-compile bad-parse "
     "band blshift bnot boolean? bor break brshift brushift buffer buffer? bxor bytes? cancel case cfunction? chr cli-main cmp "
     "comment comp compare compif compile complement comptime compwhen cond coro count curenv debug debugger-env dec def def- "
     "default default-peg-grammar defer defglobal defmacro defmacro- defn defn- describe dictionary? disasm distinct do doc "
     "doc-format dofile drop drop-until drop-while dyn each eachk eachp eachy edefer eflush empty? env-lookup eprin eprinf "
     "eprint eprintf error errorf eval eval-string even? every? extreme false false? fiber? filter find find-index first "
     "flatten flatten-into flush fn for forever forv freeze frequencies function? gccollect gcinterval gcsetinterval generate "
     "gensym get get-in getline hash idempotent? identity if if-let if-not if-with import in inc index-of indexed? int? "
     "interleave interpose invert juxt keep keys keyword keyword? kvs label last length let load-image load-image-dict loop "
     "macex macex1 make-env make-image make-image-dict mapcat marshal match max mean merge merge-into merge-module min mod nan? "
     "nat? native neg? next nil nil? not number? odd? one? or pairs parse partial partition pos? postwalk pp prewalk prin prinf "
     "print printf product prompt propagate protect put put-in quasiquote quit quote range reduce reduce2 repeat repl require "
     "resume return reverse reverse! root-env run-context scan-number seq setdyn short-fn signal slice slurp some sort sort-by "
     "sorted sorted-by spit splice stderr stdin stdout string? struct struct? sum symbol? table table? take take-until "
     "take-while trace tracev true true? truthy? try tuple? type unless unmarshal unquote untrace update update-in use values "
     "var var- varfn varglobal walk when when-let when-with while with with-dyns with-syms with-vars xprin xprinf xprint "
     "xprintf yield zero? zipcoll"sv, "array map set string symbol tuple"sv, 4},
    {"HTTP", "http", "http rest"sv, "#", "", "", "\"", "", 
     "HTTP acl connect copy delete get head lock mkcalendar mkcol move options patch post propfind proppatch put search trace "
     "unlock"sv, "", 12},
    {"Hurl", "hurl", "hurl"sv, "#", "", "", "\"'`", "", "CONNECT DELETE GET HEAD HTTP OPTIONS PATCH POST PUT TRACE"sv, "", 12},
    {"Gnuplot", "gnuplot", "gp plt gnuplot"sv, "#", "", "", "\"'", "", 
     "break call cd clear continue do else eq eval every exit fit for from help history if import in index load lower ne "
     "newhist newhistogram pause plot print printerr pwd quit raise refresh replot reread reset save shell show splot stats sum "
     "system test toggle undefine unset us using via while wi with"sv, "all array bind colornames error errorstate functions session set variables version"sv, 4},
    {"Cabal Config", "cabal", "cabal"sv, "--", "", "", "\"", "", 
     "allow-newer benchmark common constraints custom-setup elif else executable false flag foreign-library if import library "
     "optional-packages package packages source-repository test-suite true with-compiler"sv, "", 12},
    {"VHDL", "vhdl", "vhd vhdl"sv, "--", "/*", "*/", "\"", "", 
     "abs access after alias all and architecture assert assume assume_guarantee attribute begin block body buffer bus case "
     "component configuration constant context cover deallocate default disconnect downto else elsif end entity exit fairness "
     "false file for force function generate generic group guarded if impure in inertial inout is label library linkage literal "
     "loop math_1_over_e math_1_over_pi math_1_over_sqrt_2 math_2_pi math_3_pi_over_2 math_cbase_1 math_cbase_j math_czero "
     "math_deg_to_rad math_e math_log10_of_e math_log2_of_e math_log_of_10 math_log_of_2 math_pi math_pi_over_2 math_pi_over_3 "
     "math_pi_over_4 math_rad_to_deg math_sqrt_2 math_sqrt_pi mod nand new next nor not null of on open or others out package "
     "parameter port positive_real postponed principal_value procedure process property protected pure range record register "
     "reject release rem report restrict restrict_guarantee return rol ror select sequence severity shared signal sla sll sra "
     "srl strong subtype then to transport true type unaffected units until use variable view vmode vprop vunit wait when while "
     "with xnor xor"sv, 
     "array bit bit_vector boolean character complex complex_polar delay_length error failure file_open_kind file_open_status "
     "fs hr input integer line map min ms natural note now ns output positive ps real sec severity_level side signed std_logic "
     "std_logic_vector std_ulogic std_ulogic_vector string text time unsigned us warning width"sv, 5},
    {"Dhall", "dhall", "dhall"sv, "--", "{-", "-}", "\"", "", 
     "case data default deriving do else family if in instance let mdo newtype of pattern proc rec safe then type unsafe via "
     "where"sv, 
     "Bool Char Double Either FilePath Float IO IOError Int Integer Just Maybe Nothing Ordering Rational ReadS ShowS String "
     "Word"sv, 4},
    {"Unison", "unison", "u"sv, "--", "{-", "-}", "\"", "", "else false if then true use"sv, "", 4},
    {"Assembly", "asm", "asm s S"sv, ";", "/*", "*/", "\"'", "", 
     "__?alignmode?__ __alignmode__ a16 a32 a64 aaa aad aadd aam aand aas abs adc adcx add addpd addps addsd addss addsubpd "
     "addsubps adox aesdec aesdec128kl aesdec256kl aesdeclast aesdecwide128kl aesdecwide256kl aesenc aesenc128kl aesenc256kl "
     "aesenclast aesencwide128kl aesencwide256kl aesimc aeskeygenassist and andn andnpd andnps andpd andps aor arpl assign axor "
     "bextr blcfill blci blcic blcmsk blcs blendpd blendps blendvpd blendvps blsfill blsi blsic blsmsk blsr bnd bndcfgs bndcfgu "
     "bndcl bndcn bndcu bndldx bndmk bndmov bndstatus bndstx bound bp bpl bsf bsr bswap bt btc btr bts bzhi call capabilities "
     "cbw ccmpb ccmpbe ccmpf ccmpl ccmple ccmpnb ccmpnbe ccmpnl ccmpnle ccmpno ccmpns ccmpnz ccmpo ccmps ccmpt ccmpz cdq cdqe "
     "cfcmovb cfcmovbe cfcmovl cfcmovle cfcmovnb cfcmovnbe cfcmovnl cfcmovnle cfcmovno cfcmovnp cfcmovns cfcmovnz cfcmovo "
     "cfcmovp cfcmovs cfcmovz clac clc cld cldemote clflush clflushopt clgi cli clrssbsy clts clui clwb clzero cmc cmova cmovae "
     "cmovb cmovbe cmovc cmove cmovg cmovge cmovl cmovle cmovna cmovnae cmovnb cmovnbe cmovnc cmovne cmovng cmovnge cmovnl "
     "cmovnle cmovno cmovnp cmovns cmovnz cmovo cmovp cmovpe cmovpo cmovs cmovz cmp cmpbexadd cmpbxadd cmpeqpd cmpeqps cmpeqsd "
     "cmpeqss cmplepd cmpleps cmplesd cmpless cmplexadd cmpltpd cmpltps cmpltsd cmpltss cmplxadd cmpnbexadd cmpnbxadd cmpneqpd "
     "cmpneqps cmpneqsd cmpneqss cmpnlepd cmpnleps cmpnlesd cmpnless cmpnlexadd cmpnltpd cmpnltps cmpnltsd cmpnltss cmpnlxadd "
     "cmpnoxadd cmpnpxadd cmpnsxadd cmpnzxadd cmpordpd cmpordps cmpordsd cmpordss cmpoxadd cmppd cmpps cmppxadd cmps cmpsb "
     "cmpsd cmpsq cmpss cmpsw cmpsxadd cmpunordpd cmpunordps cmpunordsd cmpunordss cmpxchg cmpxchg16b cmpxchg8b cmpzxadd comisd "
     "comiss compd comps comsd comss cpuid cqo cr0 cr2 cr3 cr4 cr8 crc32 ctestb ctestbe ctestf ctestl ctestle ctestnb ctestnbe "
     "ctestnl ctestnle ctestno ctestns ctestnz ctesto ctests ctestt ctestz cvtdq2pd cvtdq2ps cvtpd1pi cvtpd2dq cvtpd2pi "
     "cvtpd2ps cvtph2ps cvtpi2pd cvtpi2ps cvtps2dq cvtps2pd cvtps2ph cvtps2pi cvtsd2si cvtsd2ss cvtsi2sd cvtsi2ss cvtss2sd "
     "cvtss2si cvttpd1pi cvttpd2dq cvttpd2pi cvttps2dq cvttps2pi cvttsd2si cvttss2si cwd cwde daa das db dd ddq dec defailas "
     "define defined defstr deftok di dil div divpd divps divsd divss do dppd dpps dq dqword dr dr8 dr9 dt dw dword dy dz "
     "eaccept eacceptcopy eadd eaug eblock ebp ecreate edbgrd edbgwr edeccssa edi eenter eexit eextend efer eflags egetkey "
     "einit eip eldb eldu elif elifdef else emms emodpe emodpr emodt encls enclu encodekey128 encodekey256 endbr32 endbr64 "
     "endbranch endif endmacro endrep enqcmd enqcmds enter enteraccs epa eremove ereport eresume erets eretu error esi esp "
     "etrack eupdatesvn everifyreport2 evex ewb exitac exitrep extractps extrq f2xm1 fabs fadd faddp far fbld fbstp fchs fclex "
     "fcmovb fcmovbe fcmove fcmovnb fcmovnbe fcmovne fcmovnu fcmovu fcom fcomi fcomip fcomp fcompp fcos fdecstp fdiv fdivp "
     "fdivr fdivrp femms ffree fiadd ficom ficomp fidiv fidivr fild fimul fincstp finit fist fistp fisttp fisub fisubr flags "
     "fld fld1 fldcw fldenv fldl2e fldl2t fldlg2 fldln2 fldpi fldz fmaddpd fmaddps fmaddsd fmaddss fmsubpd fmsubps fmsubsd "
     "fmsubss fmul fmulp fnclex fninit fnmaddpd fnmaddps fnmaddsd fnmaddss fnmsubpd fnmsubps fnmsubsd fnmsubss fnop fnsave "
     "fnstcw fnstenv fnstsw fpatan fpr fprem fprem1 fptan frczpd frczps frczsd frczss frndint frstor fsave fscale fsin fsincos "
     "fsqrt fst fstcw fstenv fstp fstsw fsub fsubp fsubr fsubrp ftst fucom fucomi fucomip fucomp fucompp fwait fxam fxch "
     "fxrstor fxrstor64 fxsave fxsave64 fxtract fyl2x fyl2xp1 gdt gdtr getsec gf2p8affineinvqb gf2p8affineqb gf2p8mulb haddpd "
     "haddps hlt hreset hsubpd hsubps ibhf ibpb icebp idefine idiv idt idtr if ifctx ifdef ifempty ifenv ifid ifidn ifidni "
     "ifmacro ifn ifnctx ifndef ifnempty ifnenv ifnid ifnidn ifnidni ifnmacro ifnnum ifnstr ifntoken ifnum ifstr iftoken "
     "ifusable ifusing imacro import imul in inc include incssp incsspd incsspq inf ins insb insd insertps insertq insw int03 "
     "int1 int3 into invd invept invlpg invlpga invlpgb invpcid invvpid ip iret iretd iretq iretw is isctx isdef isempty isenv "
     "isid isidn isidni ismacro isn isnctx isndef isnempty isnenv isnid isnidn isnidni isnmacro isnnum isnstr isntoken isnum "
     "isstr istoken ixdefine ja jae jb jbe jc jcxz je jecxz jg jge jl jle jmp jmpabs jna jnae jnb jnbe jnc jne jng jnge jnl "
     "jnle jno jnp jns jnz jo jp jpe jpo jrcxz js jz kaddb kaddd kaddq kaddw kandb kandd kandnb kandnd kandnq kandnw kandq "
     "kandw kmovb kmovd kmovq kmovw knotb knotd knotq knotw korb kord korq kortestb kortestd kortestq kortestw korw kshiftlb "
     "kshiftld kshiftlq kshiftlw kshiftrb kshiftrd kshiftrq kshiftrw ktestb ktestd ktestq ktestw kunpckbw kunpckdq kunpckwd "
     "kxnorb kxnord kxnorq kxnorw kxorb kxord kxorq kxorw lahf lar lddqu ldmxcsr ldt ldtilecfg ldtr lea leave lfence lgdt lidt "
     "line lkgs lldt llwpcb lmsw loadiwkey lock lods lodsb lodsd lodsq lodsw loop loope loopne loopnz loopz lsl ltr lwpins "
     "lwpval lzcnt macro maskmovdqu maskmovq maxpd maxps maxsd maxss mcommit mfence minpd minps minsd minss mm monitor monitorx "
     "montmul mov movapd movaps movbe movd movddup movdir64b movdiri movdq2q movdqa movdqu movhlps movhpd movhps movlhps movlpd "
     "movlps movmskpd movmskps movntdq movntdqa movnti movntpd movntps movntq movntsd movntss movq movq2dq movrs movrsb movrsd "
     "movrsq movrsw movs movsb movsd movshdup movsldup movsq movss movsw movsx movsxd movupd movups movzx mpsadbw mul mulpd "
     "mulps mulsd mulss mulx mwait mwaitx mxcsr nan near neg nobnd nop nosplit not o16 o32 o64 or orpd orps out outs outsb "
     "outsd outsw oword pabsb pabsd pabsq pabsw packssdw packsswb packusdw packuswb paddb paddd paddq paddsb paddsiw paddsw "
     "paddusb paddusw paddw palignr pand pandn parameters pause pavgb pavgusb pavgw pblendvb pblendw pbndkb pclmulhqhdq "
     "pclmulhqhqdq pclmulhqlqdq pclmullqhdq pclmullqhqdq pclmullqlqdq pclmulqdq pcmov pcmpeqb pcmpeqd pcmpeqq pcmpeqw pcmpestri "
     "pcmpestrm pcmpgtb pcmpgtd pcmpgtq pcmpgtw pcmpistri pcmpistrm pcomb pcomd pcommit pcomq pcomub pcomud pcomuq pcomuw pcomw "
     "pconfig pdep permpd permps pext pextrb pextrd pextrq pextrw pf2id pf2iw pfacc pfadd pfcmpeq pfcmpge pfcmpgt pfmax pfmin "
     "pfmul pfnacc pfpnacc pfrcp pfrcpit1 pfrcpit2 pfrsqit1 pfrsqrt pfsub pfsubr phaddbd phaddbq phaddbw phaddd phadddq phaddsw "
     "phaddubd phaddubq phaddubw phaddudq phadduwd phadduwq phaddw phaddwd phaddwq phminposuw phsubbw phsubd phsubdq phsubsw "
     "phsubw phsubwd pi2fd pi2fw pinsrb pinsrd pinsrq pinsrw pmacsdd pmacsdqh pmacsdql pmacssdd pmacssdqh pmacssdql pmacsswd "
     "pmacssww pmacswd pmacsww pmadcsswd pmadcswd pmaddubsw pmaddwd pmaxq pmaxsb pmaxsd pmaxsq pmaxsw pmaxub pmaxud pmaxuq "
     "pmaxuw pminq pminsb pminsd pminsq pminsw pminub pminud pminuq pminuw pmovmskb pmovsxbd pmovsxbq pmovsxbw pmovsxdq "
     "pmovsxwd pmovsxwq pmovzxbd pmovzxbq pmovzxbw pmovzxdq pmovzxwd pmovzxwq pmuldq pmulhrsw pmulhrw pmulhuw pmulhw pmulld "
     "pmullq pmullw pmuludq pop pop2 pop2p popa popad popcnt popf popfd popfq por pperm pragma prefetch prefetchit0 prefetchit1 "
     "prefetchnta prefetchrst2 prefetcht0 prefetcht1 prefetcht2 prefetchw prefetchwt1 protb protd protq protw psadbw pshab "
     "pshad pshaq pshaw pshlb pshld pshlq pshlw pshufb pshufd pshufhw pshuflw pshufw psignb psignd psignw pslld pslldq psllq "
     "psllw psmash psrad psraq psraw psrld psrldq psrlq psrlw psubb psubd psubq psubsb psubsw psubusb psubusw psubw pswapd "
     "ptest ptwrite punpckhbw punpckhdq punpckhqdq punpckhwd punpcklbw punpckldq punpcklqdq punpcklwd push push2 push2p pusha "
     "pushad pushf pushfd pushfq pvalidate pxor qnan qword r8 r8b r8d r8l r8w r9 r9b r9d r9l r9w rbp rcl rcpps rcpss rcr rd-sae "
     "rdfsbase rdgsbase rdi rdmsr rdmsrlist rdpid rdpkru rdpmc rdpru rdrand rdseed rdshr rdssp rdsspd rdsspq rdtsc rdtscp rel "
     "rep repe repne repnz repz resb resd reso resq rest resw resy resz ret retf retn rex rflags rip rmpadjust rmpchkd rmpopt "
     "rmpquery rmpread rmpupdate rn-sae rol ror rorx rotate roundpd roundps roundsd roundss rsdc rsi rsm rsp rsqrtps rsqrtss "
     "rstorssp ru-sae rz-sae sae sahf sal salc sar sarx saveprevssp savessp sbb sbyte scas scasb scasd scasq scasw sdword "
     "seamcall senduipi senter serialize seta setae setb setbe setc sete setg setge setl setle setna setnae setnb setnbe setnc "
     "setne setng setnge setnl setnle setno setnp setns setnz seto setp setpe setpo sets setssbsy setz sexit sfence sgdt "
     "sha1msg1 sha1msg2 sha1nexte sha1rnds4 sha256msg1 sha256msg2 sha256rnds2 shl shld shlx shr shrd shrx shufpd shufps si sidt "
     "sil skinit sldt slwpcb smctrl smi smsw snan sp spl sqrtpd sqrtps sqrtsd sqrtss sqword st stac stc std stgi sti stmxcsr "
     "stos stosb stosd stosq stosw strict strlen sttilecfg stui sub subpd subps subsd subss substr svdc swapgs sword syscall "
     "syscfg sysenter sysexit sysret t1mskc tcmmimfp16ps tcmmrlfp16ps tcvtrowd2ps tcvtrowps2bf16h tcvtrowps2bf16l tcvtrowps2phh "
     "tcvtrowps2phl tdcall tdpbf16ps tdpbf8ps tdpbhf8ps tdpfp16ps tdphbf8ps tdphf8ps test testui tileloadd tileloaddrs "
     "tileloaddrst1 tileloaddt1 tilemovrow tilerelease tilestored tilezero tlbsync tmm top1pd top1ps top2phps top4mxbssps "
     "top4mxbsups top4mxbusps top4mxbuups top8fmxbf4ps top8fmxnssps top8fmxnsups top8fmxnusps top8fmxnuups tpause tpr tr tword "
     "tzcnt tzmsk ucomisd ucomiss ud ud1 ud2 uiret umonitor umwait undef undefalias unimacro unmacro unpckhpd unpckhps unpcklpd "
     "unpcklps urdmsr use uwrmsr v4fmaddps v4fmaddss v4fnmaddps v4fnmaddss vaddbf16 vaddpd vaddph vaddps vaddsd vaddsh vaddss "
     "vaddsubpd vaddsubps vaesdec vaesdeclast vaesenc vaesenclast vaesimc vaeskeygenassist valignd valignq vandnpd vandnps "
     "vandpd vandps vbcstnebf162ps vbcstnesh2ps vbitrev vblendmpd vblendmps vblendpd vblendps vblendvpd vblendvps "
     "vbmacor16x16x16 vbmacxor16x16x16 vbroadcastf128 vbroadcastf32x2 vbroadcastf32x4 vbroadcastf32x8 vbroadcastf64x2 "
     "vbroadcastf64x4 vbroadcasti128 vbroadcasti32x2 vbroadcasti32x4 vbroadcasti32x8 vbroadcasti64x2 vbroadcasti64x4 "
     "vbroadcastsd vbroadcastss vcmpbf16 vcmpeq_ospd vcmpeq_osps vcmpeq_ossd vcmpeq_osss vcmpeq_uqpd vcmpeq_uqps vcmpeq_uqsd "
     "vcmpeq_uqss vcmpeq_uspd vcmpeq_usps vcmpeq_ussd vcmpeq_usss vcmpeqpd vcmpeqps vcmpeqsd vcmpeqss vcmpfalse_ospd "
     "vcmpfalse_osps vcmpfalse_ossd vcmpfalse_osss vcmpfalsepd vcmpfalseps vcmpfalsesd vcmpfalsess vcmpge_oqpd vcmpge_oqps "
     "vcmpge_oqsd vcmpge_oqss vcmpgepd vcmpgeps vcmpgesd vcmpgess vcmpgt_oqpd vcmpgt_oqps vcmpgt_oqsd vcmpgt_oqss vcmpgtpd "
     "vcmpgtps vcmpgtsd vcmpgtss vcmple_oqpd vcmple_oqps vcmple_oqsd vcmple_oqss vcmplepd vcmpleps vcmplesd vcmpless "
     "vcmplt_oqpd vcmplt_oqps vcmplt_oqsd vcmplt_oqss vcmpltpd vcmpltps vcmpltsd vcmpltss vcmpneq_oqpd vcmpneq_oqps "
     "vcmpneq_oqsd vcmpneq_oqss vcmpneq_ospd vcmpneq_osps vcmpneq_ossd vcmpneq_osss vcmpneq_uspd vcmpneq_usps vcmpneq_ussd "
     "vcmpneq_usss vcmpneqpd vcmpneqps vcmpneqsd vcmpneqss vcmpnge_uqpd vcmpnge_uqps vcmpnge_uqsd vcmpnge_uqss vcmpngepd "
     "vcmpngeps vcmpngesd vcmpngess vcmpngt_uqpd vcmpngt_uqps vcmpngt_uqsd vcmpngt_uqss vcmpngtpd vcmpngtps vcmpngtsd vcmpngtss "
     "vcmpnle_uqpd vcmpnle_uqps vcmpnle_uqsd vcmpnle_uqss vcmpnlepd vcmpnleps vcmpnlesd vcmpnless vcmpnlt_uqpd vcmpnlt_uqps "
     "vcmpnlt_uqsd vcmpnlt_uqss vcmpnltpd vcmpnltps vcmpnltsd vcmpnltss vcmpord_spd vcmpord_sps vcmpord_ssd vcmpord_sss "
     "vcmpordpd vcmpordps vcmpordsd vcmpordss vcmppd vcmpph vcmpps vcmpsd vcmpsh vcmpss vcmptrue_uspd vcmptrue_usps "
     "vcmptrue_ussd vcmptrue_usss vcmptruepd vcmptrueps vcmptruesd vcmptruess vcmpunord_spd vcmpunord_sps vcmpunord_ssd "
     "vcmpunord_sss vcmpunordpd vcmpunordps vcmpunordsd vcmpunordss vcomisbf16 vcomisd vcomish vcomiss vcompresspd vcompressps "
     "vcompressw vcomxsd vcomxsh vcomxss vcvt2bf162bf4s vcvt2bf162bf8 vcvt2bf162bf8s vcvt2bf162hf8 vcvt2bf162hf8s vcvt2bf162sns "
     "vcvt2bf162uf8 vcvt2bf162uf8s vcvt2bf162uns vcvt2ph2bf4s vcvt2ph2bf8 vcvt2ph2bf8s vcvt2ph2hf8 vcvt2ph2hf8s vcvt2ph2sns "
     "vcvt2ph2uf8 vcvt2ph2uf8s vcvt2ph2uns vcvt2ps2phx vcvtbf162bf4s vcvtbf162bf8 vcvtbf162bf8s vcvtbf162hf8 vcvtbf162hf8s "
     "vcvtbf162ibs vcvtbf162iubs vcvtbf162sns vcvtbf162uf8 vcvtbf162uf8s vcvtbf162uns vcvtbf42hf8 vcvtbf62hf8 vcvtbf82bf16 "
     "vcvtbf82bf4s vcvtbf82bf6s vcvtbf82hf6s vcvtbf82ps vcvtbiasbf162bf4s vcvtbiasbf162bf8 vcvtbiasbf162bf8s vcvtbiasbf162hf8 "
     "vcvtbiasbf162hf8s vcvtbiasbf162sns vcvtbiasbf162uf8 vcvtbiasbf162uf8s vcvtbiasbf162uns vcvtbiasph2bf4s vcvtbiasph2bf8 "
     "vcvtbiasph2bf8s vcvtbiasph2hf8 vcvtbiasph2hf8s vcvtbiasph2sns vcvtbiasph2uf8 vcvtbiasph2uf8s vcvtbiasph2uns "
     "vcvtbiasps2bf8 vcvtbiasps2bf8s vcvtbiasps2hf8 vcvtbiasps2hf8s vcvtdq2pd vcvtdq2ph vcvtdq2ps vcvthf62hf8 vcvthf82bf16 "
     "vcvthf82bf4s vcvthf82bf6s vcvthf82hf6s vcvthf82ph vcvthf82ps vcvtne2ps2bf16 vcvtnebf162ps vcvtneebf162ps vcvtneeph2ps "
     "vcvtneobf162ps vcvtneoph2ps vcvtneph2ps vcvtneps2bf16 vcvtpd2dq vcvtpd2ph vcvtpd2ps vcvtpd2qq vcvtpd2udq vcvtpd2uqq "
     "vcvtpd2usi vcvtph2bf4s vcvtph2bf8 vcvtph2bf8s vcvtph2dq vcvtph2hf8 vcvtph2hf8s vcvtph2ibs vcvtph2iubs vcvtph2pd vcvtph2ps "
     "vcvtph2psx vcvtph2qq vcvtph2sns vcvtph2udq vcvtph2uf8 vcvtph2uf8s vcvtph2uns vcvtph2uqq vcvtph2uw vcvtph2w vcvtps2bf8 "
     "vcvtps2bf8s vcvtps2dq vcvtps2hf8 vcvtps2hf8s vcvtps2ibs vcvtps2iubs vcvtps2pd vcvtps2ph vcvtps2phx vcvtps2qq vcvtps2udq "
     "vcvtps2uqq vcvtps2usi vcvtqq2pd vcvtqq2ph vcvtqq2ps vcvtrops2bf8 vcvtrops2bf8s vcvtrops2hf8 vcvtrops2hf8s vcvtsd2sh "
     "vcvtsd2si vcvtsd2ss vcvtsd2udq vcvtsd2usi vcvtsh2sd vcvtsh2si vcvtsh2ss vcvtsh2usi vcvtsi2sd vcvtsi2sh vcvtsi2ss "
     "vcvtss2sd vcvtss2sh vcvtss2si vcvtss2udq vcvtss2usi vcvttbf162ibs vcvttbf162iubs vcvttpd2dq vcvttpd2dqs vcvttpd2qq "
     "vcvttpd2qqs vcvttpd2udq vcvttpd2udqs vcvttpd2uqq vcvttpd2uqqs vcvttpd2usi vcvttph2dq vcvttph2ibs vcvttph2iubs vcvttph2qq "
     "vcvttph2udq vcvttph2uqq vcvttph2uw vcvttph2w vcvttps2dq vcvttps2dqs vcvttps2ibs vcvttps2iubs vcvttps2qq vcvttps2qqs "
     "vcvttps2udq vcvttps2udqs vcvttps2uqq vcvttps2uqqs vcvttps2usi vcvttsd2si vcvttsd2sis vcvttsd2udq vcvttsd2usi vcvttsd2usis "
     "vcvttsh2si vcvttsh2usi vcvttss2si vcvttss2sis vcvttss2udq vcvttss2usi vcvttss2usis vcvtudq2pd vcvtudq2ph vcvtudq2ps "
     "vcvtuqq2pd vcvtuqq2ph vcvtuqq2ps vcvtusi2sd vcvtusi2sh vcvtusi2ss vcvtuw2ph vcvtw2ph vdbpsadbw vdivbf16 vdivpd vdivph "
     "vdivps vdivsd vdivsh vdivss vdpbf16ps vdppd vdpphps vdpps verr verw vex vex2 vex3 vexp2pd vexp2ps vexp2sd vexp2ss "
     "vexpandpd vexpandps vextractf128 vextractf32x4 vextractf32x8 vextractf64x2 vextractf64x4 vextracti128 vextracti32x4 "
     "vextracti32x8 vextracti64x2 vextracti64x4 vextractps vfcmaddcph vfcmaddcsh vfcmulcph vfcmulcsh vfixupimmpd vfixupimmps "
     "vfixupimmsd vfixupimmss vfmadd132bf16 vfmadd132pd vfmadd132ph vfmadd132ps vfmadd132sd vfmadd132sh vfmadd132ss "
     "vfmadd213bf16 vfmadd213pd vfmadd213ph vfmadd213ps vfmadd213sd vfmadd213sh vfmadd213ss vfmadd231bf16 vfmadd231pd "
     "vfmadd231ph vfmadd231ps vfmadd231sd vfmadd231sh vfmadd231ss vfmaddcph vfmaddcsh vfmaddpd vfmaddps vfmaddsd vfmaddss "
     "vfmaddsub132pd vfmaddsub132ph vfmaddsub132ps vfmaddsub213pd vfmaddsub213ph vfmaddsub213ps vfmaddsub231pd vfmaddsub231ph "
     "vfmaddsub231ps vfmaddsubpd vfmaddsubps vfmsub132bf16 vfmsub132pd vfmsub132ph vfmsub132ps vfmsub132sd vfmsub132sh "
     "vfmsub132ss vfmsub213bf16 vfmsub213pd vfmsub213ph vfmsub213ps vfmsub213sd vfmsub213sh vfmsub213ss vfmsub231bf16 "
     "vfmsub231pd vfmsub231ph vfmsub231ps vfmsub231sd vfmsub231sh vfmsub231ss vfmsubadd132pd vfmsubadd132ph vfmsubadd132ps "
     "vfmsubadd213pd vfmsubadd213ph vfmsubadd213ps vfmsubadd231pd vfmsubadd231ph vfmsubadd231ps vfmsubaddpd vfmsubaddps "
     "vfmsubpd vfmsubps vfmsubsd vfmsubss vfmulcph vfmulcsh vfnmadd132bf16 vfnmadd132pd vfnmadd132ph vfnmadd132ps vfnmadd132sd "
     "vfnmadd132sh vfnmadd132ss vfnmadd213bf16 vfnmadd213pd vfnmadd213ph vfnmadd213ps vfnmadd213sd vfnmadd213sh vfnmadd213ss "
     "vfnmadd231bf16 vfnmadd231pd vfnmadd231ph vfnmadd231ps vfnmadd231sd vfnmadd231sh vfnmadd231ss vfnmaddpd vfnmaddps "
     "vfnmaddsd vfnmaddss vfnmsub132bf16 vfnmsub132pd vfnmsub132ph vfnmsub132ps vfnmsub132sd vfnmsub132sh vfnmsub132ss "
     "vfnmsub213bf16 vfnmsub213pd vfnmsub213ph vfnmsub213ps vfnmsub213sd vfnmsub213sh vfnmsub213ss vfnmsub231bf16 vfnmsub231pd "
     "vfnmsub231ph vfnmsub231ps vfnmsub231sd vfnmsub231sh vfnmsub231ss vfnmsubpd vfnmsubps vfnmsubsd vfnmsubss vfpclassbf16 "
     "vfpclasspd vfpclassph vfpclassps vfpclasssd vfpclasssh vfpclassss vfrczpd vfrczps vfrczsd vfrczss vgatherdd vgatherdpd "
     "vgatherdps vgatherdq vgatherdqpd vgatherdqps vgatherpf0dpd vgatherpf0dps vgatherpf0qpd vgatherpf0qps vgatherpf1dpd "
     "vgatherpf1dps vgatherpf1qpd vgatherpf1qps vgatherqd vgatherqpd vgatherqps vgatherqq vgetexpbf16 vgetexppd vgetexpph "
     "vgetexpps vgetexpsd vgetexpsh vgetexpss vgetmantbf16 vgetmantpd vgetmantph vgetmantps vgetmantsd vgetmantsh vgetmantss "
     "vgf2p8affineinvqb vgf2p8affineqb vgf2p8mulb vhaddpd vhaddps vhsubpd vhsubps vinsertf128 vinsertf32x4 vinsertf32x8 "
     "vinsertf64x2 vinsertf64x4 vinserti128 vinserti32x4 vinserti32x8 vinserti64x2 vinserti64x4 vinsertps vlddqu vldmxcsr "
     "vmaskmov vmaskmovdqu vmaskmovpd vmaskmovps vmaxbf16 vmaxpd vmaxph vmaxps vmaxsd vmaxsh vmaxss vmcall vmclear vmfunc "
     "vmgexit vminbf16 vminmaxbf16 vminmaxpd vminmaxph vminmaxps vminmaxsd vminmaxsh vminmaxss vminpd vminph vminps vminsd "
     "vminsh vminss vmlaunch vmload vmmcall vmovapd vmovaps vmovd vmovddup vmovdqa vmovdqa32 vmovdqa64 vmovdqu vmovdqu16 "
     "vmovdqu32 vmovdqu64 vmovdqu8 vmovhlps vmovhpd vmovhps vmovlhps vmovlpd vmovlps vmovmskpd vmovmskps vmovntdq vmovntdqa "
     "vmovntpd vmovntps vmovq vmovrs vmovrsb vmovrsd vmovrsq vmovrsw vmovsd vmovsh vmovshdup vmovsldup vmovss vmovupd vmovups "
     "vmovw vmpsadbw vmptrld vmptrst vmread vmresume vmrun vmsave vmulbf16 vmulpd vmulph vmulps vmulsd vmulsh vmulss vmwrite "
     "vmxoff vmxon vorpd vorps vp2intersectd vp2intersectq vp4dpwssd vp4dpwssds vpabsb vpabsd vpabsq vpabsw vpackssdw vpacksswb "
     "vpackusdw vpackuswb vpaddb vpaddd vpaddq vpaddsb vpaddsw vpaddusb vpaddusw vpaddw vpalignr vpand vpandd vpandn vpandnd "
     "vpandnq vpandq vpavgb vpavgw vpblendd vpblendmb vpblendmd vpblendmq vpblendmw vpblendvb vpblendw vpbroadcastb "
     "vpbroadcastd vpbroadcasti32x4 vpbroadcastmb2q vpbroadcastmw2d vpbroadcastq vpbroadcastw vpclmulhqhdq vpclmulhqhqdq "
     "vpclmulhqlqdq vpclmullqhdq vpclmullqhqdq vpclmullqlqdq vpclmulqdq vpcmov vpcmpb vpcmpd vpcmpeq vpcmpeqb vpcmpeqd vpcmpeqq "
     "vpcmpeqw vpcmpestri vpcmpestrm vpcmpgtb vpcmpgtd vpcmpgtq vpcmpgtw vpcmpistri vpcmpistrm vpcmple vpcmplt vpcmpneq "
     "vpcmpnle vpcmpnlt vpcmpq vpcmpub vpcmpud vpcmpuq vpcmpuw vpcmpw vpcomb vpcomd vpcomeqb vpcomequw vpcomfalseb vpcomfalseuw "
     "vpcomgeb vpcomgeuw vpcomgtb vpcomgtuw vpcomleb vpcomleuw vpcomltb vpcomltuw vpcomneqb vpcomnequw vpcompressb vpcompressd "
     "vpcompressq vpcompressw vpcomq vpcomtrueb vpcomtrueuw vpcomub vpcomud vpcomuq vpcomuw vpcomw vpconflictd vpconflictq "
     "vpdpbssd vpdpbssds vpdpbsud vpdpbsuds vpdpbusd vpdpbusds vpdpbuud vpdpbuuds vpdpwssd vpdpwssds vpdpwsud vpdpwsuds "
     "vpdpwusd vpdpwusds vpdpwuud vpdpwuuds vperm2f128 vperm2i128 vpermb vpermd vpermi2b vpermi2d vpermi2pd vpermi2ps vpermi2q "
     "vpermi2w vpermil2pd vpermil2ps vpermilpd vpermilps vpermpd vpermps vpermq vperms vpermt2b vpermt2d vpermt2pd vpermt2ps "
     "vpermt2q vpermt2w vpermw vpexpandb vpexpandd vpexpandq vpexpandw vpextrb vpextrd vpextrq vpextrtd vpextrw vpgatherdd "
     "vpgatherdq vpgatherqd vpgatherqq vphaddbd vphaddbq vphaddbw vphaddd vphadddq vphaddsw vphaddubd vphaddubq vphaddubw "
     "vphaddudq vphadduwd vphadduwq vphaddw vphaddwd vphaddwq vphminposuw vphsubbw vphsubd vphsubdq vphsubsw vphsubw vphsubwd "
     "vpinsrb vpinsrd vpinsrq vpinsrw vpinterleavehb vpinterleavehw vpinterleavelb vpinterleavelw vplzcntd vplzcntq vpmacsdd "
     "vpmacsdqh vpmacsdql vpmacssdd vpmacssdqh vpmacssdql vpmacsswd vpmacssww vpmacswd vpmacsww vpmadcsswd vpmadcswd "
     "vpmadd52huq vpmadd52luq vpmaddubsw vpmaddwd vpmaskmovd vpmaskmovq vpmaxsb vpmaxsd vpmaxsq vpmaxsw vpmaxub vpmaxud vpmaxuq "
     "vpmaxuw vpminsb vpminsd vpminsq vpminsw vpminub vpminud vpminuq vpminuw vpmldsabflydq vpmovb2d vpmovb2m vpmovd2m vpmovdb "
     "vpmovdw vpmovm2b vpmovm2d vpmovm2q vpmovm2w vpmovmskb vpmovq2m vpmovqb vpmovqd vpmovqw vpmovsdb vpmovsdw vpmovsqb "
     "vpmovsqd vpmovsqw vpmovssdb vpmovswb vpmovsxbd vpmovsxbq vpmovsxbw vpmovsxdq vpmovsxwd vpmovsxwq vpmovusdb vpmovusdw "
     "vpmovusqb vpmovusqd vpmovusqw vpmovuswb vpmovw2m vpmovwb vpmovzxbd vpmovzxbq vpmovzxbw vpmovzxdq vpmovzxwd vpmovzxwq "
     "vpmpovb2m vpmpovd2m vpmpovq2m vpmpovw2m vpmuldq vpmulhrsw vpmulhuw vpmulhw vpmulld vpmullq vpmullw vpmultishiftqb "
     "vpmuludq vpopcntb vpopcntd vpopcntq vpopcntw vpor vpord vporq vpperm vprold vprolq vprolvd vprolvq vprord vprorq vprorrd "
     "vprorrq vprorvd vprorvq vprotb vprotd vprotq vprotw vpsadbw vpscatterdd vpscatterdq vpscatterqd vpscatterqq vpshab vpshad "
     "vpshaq vpshaw vpshlb vpshld vpshldd vpshldq vpshldvd vpshldvq vpshldvw vpshldw vpshlq vpshlw vpshrdd vpshrdq vpshrdvd "
     "vpshrdvq vpshrdvw vpshrdw vpshufb vpshufbitqmb vpshufd vpshufhw vpshuflw vpshufps vpsignb vpsignd vpsignw vpslld vpslldq "
     "vpsllq vpsllvd vpsllvq vpsllvw vpsllw vpsrad vpsraq vpsravd vpsravq vpsravw vpsraw vpsrld vpsrldq vpsrlq vpsrlvd vpsrlvq "
     "vpsrlvw vpsrlw vpsubb vpsubd vpsubq vpsubsb vpsubsw vpsubusb vpsubusw vpsubw vpterlogd vpterlogq vpternlogd vpternlogq "
     "vptest vptestmb vptestmd vptestmq vptestmw vptestnmb vptestnmd vptestnmq vptestnmw vpunpckhbw vpunpckhdq vpunpckhqdq "
     "vpunpckhwd vpunpcklbw vpunpckldq vpunpcklqdq vpunpcklwd vpxor vpxord vpxorq vrangepd vrangeps vrangesd vrangess vrcp14pd "
     "vrcp14ps vrcp14sd vrcp14ss vrcp28pd vrcp28ps vrcp28sd vrcp28ss vrcpbf16 vrcpph vrcpps vrcpsh vrcpss vreducebf16 vreducepd "
     "vreduceph vreduceps vreducesd vreducesh vreducess vrndscalebf16 vrndscalepd vrndscaleph vrndscaleps vrndscalesd "
     "vrndscalesh vrndscaless vroundpd vroundps vroundsd vroundss vrsqrt14pd vrsqrt14ps vrsqrt14sd vrsqrt14ss vrsqrt28pd "
     "vrsqrt28ps vrsqrt28sd vrsqrt28ss vrsqrtbf16 vrsqrtph vrsqrtps vrsqrtsh vrsqrtss vscalefbf16 vscalefpd vscalefph vscalefps "
     "vscalefsd vscalefsh vscalefss vscalepd vscaleph vscaleps vscalesd vscalesh vscaless vscatterdpd vscatterdps "
     "vscatterpf0dpd vscatterpf0dps vscatterpf0qpd vscatterpf0qps vscatterpf1dpd vscatterpf1dps vscatterpf1qpd vscatterpf1qps "
     "vscatterqpd vscatterqps vsha512msg1 vsha512msg2 vsha512rnds2 vshuff32x2 vshuff32x4 vshuff64x2 vshuff64x4 vshufi32x2 "
     "vshufi32x4 vshufi64x2 vshufi64x4 vshufpd vshufps vsm3msg1 vsm3msg2 vsm3rnds2 vsm4key4 vsm4rnds4 vsqrtbf16 vsqrtpd vsqrtph "
     "vsqrtps vsqrtsd vsqrtsh vsqrtss vstmxcsr vsubbf16 vsubpd vsubph vsubps vsubsd vsubsh vsubss vtestpd vtestps vucomisd "
     "vucomish vucomiss vucomxsd vucomxsh vucomxss vunpackb vunpckhpd vunpckhps vunpcklpd vunpcklps vxorpd vxorps vzeroall "
     "vzeroupper wait wakeup warning wbinvd wbnoinvd word wrfsbase wrgsbase wrmsr wrmsrlist wrmsrns wrpkru wrshr wrss wrssd "
     "wrssq wruss wrussd wrussq xabort xacquire xadd xbegin xchg xcryptcbc xcryptcfb xcryptctr xcryptecb xcryptofb xdefine xend "
     "xgetbv xlat xlatb xmm30 xmm31 xor xorpd xorps xrelease xresldtrk xrstor xrstor64 xrstors xrstors64 xsave xsave64 xsavec "
     "xsavec64 xsaveopt xsaveopt64 xsaves xsaves64 xsetbv xsha1 xsha256 xstore xstorerng xsusldtrk xtest ymm30 ymm31 yword "
     "zmm30 zmm31 zword"sv, "byte int str"sv, 13},
    {"Nasm", "nasm", "nasm"sv, ";", "", "", "\"'", "", 
     "__bits__ __date__ __file__ __format__ __global_offset_table_ __line__ __nasm_major__ __nasm_minor__ __nasm_version__ "
     "__sect__ __time__ _global_offset_table_ a16 a32 aaa aad aadd aam aand aas absolute adc adcx add addpd addps addsd addss "
     "addsubpd addsubps adox aesdec aesdeclast aesenc aesenclast aesimc aeskeygenassist align alignb and andn andnpd andnps "
     "andpd andps arpl assign axor bb0_reset bb1_reset bextr blcfill blci blcic blcmsk blcs blendpd blendps blendvpd blendvps "
     "blsfill blsi blsic blsmsk blsr bndcl bndcn bndcu bndldx bndmk bndmov bndstx bound bsf bsr bswap bt btc btr bts bzhi call "
     "cbw cdq cdqe clac clc cld cldemote clear clflush clflushopt clgi cli clrssbsy clts clui clwb clzero cmc cmova cmovae "
     "cmovb cmovbe cmovc cmove cmovg cmovge cmovl cmovle cmovna cmovnae cmovnb cmovnbe cmovnc cmovne cmovng cmovnge cmovnl "
     "cmovnle cmovno cmovnp cmovns cmovnz cmovo cmovp cmovpe cmovpo cmovs cmovz cmp cmpbexadd cmpbxadd cmpeqpd cmpeqps cmpeqsd "
     "cmpeqss cmplepd cmpleps cmplesd cmpless cmplexadd cmpltpd cmpltps cmpltsd cmpltss cmplxadd cmpnbexadd cmpnbxadd cmpneqpd "
     "cmpneqps cmpneqsd cmpneqss cmpnlepd cmpnleps cmpnlesd cmpnless cmpnlexadd cmpnltpd cmpnltps cmpnltsd cmpnltss cmpnlxadd "
     "cmpnoxadd cmpnpxadd cmpnsxadd cmpnzxadd cmpordpd cmpordps cmpordsd cmpordss cmpoxadd cmppd cmpps cmppxadd cmpsb cmpsd "
     "cmpsq cmpss cmpsw cmpsxadd cmpunordpd cmpunordps cmpunordsd cmpunordss cmpxchg cmpxchg16b cmpxchg486 cmpxchg8b cmpzxadd "
     "comisd comiss common cpu_read cpu_write cpuid cqo crc32 cvtdq2pd cvtdq2ps cvtpd2dq cvtpd2pi cvtpd2ps cvtpi2pd cvtpi2ps "
     "cvtps2dq cvtps2pd cvtps2pi cvtsd2si cvtsd2ss cvtsi2sd cvtsi2ss cvtss2sd cvtss2si cvttpd2dq cvttpd2pi cvttps2dq cvttps2pi "
     "cvttsd2si cvttss2si cwd cwde daa das db dd dec def default define div divpd divps divsd divss dmint do dppd dpps dq dt dw "
     "dy dz elif else elsif emms encls enclu enclv endbr32 endbr64 endfor endif endproc endrep endsection endsegment endwhile "
     "enqcmd enqcmds enter epilogue equ erets eretu error exit exitrep export extern extractps extrq f2xm1 fabs fadd faddp "
     "fatal fbld fbstp fchs fclex fcmovb fcmovbe fcmove fcmovnb fcmovnbe fcmovne fcmovnu fcmovu fcom fcomi fcomip fcomp fcompp "
     "fcos fdecstp fdisi fdiv fdivp fdivr fdivrp femms feni ffree ffreep fiadd ficom ficomp fidiv fidivr fild fimul fincstp "
     "finit fist fistp fisttp fisub fisubr fld fld1 fldcw fldenv fldl2e fldl2t fldlg2 fldln2 fldpi fldz fmul fmulp fnclex "
     "fndisi fneni fninit fnop fnsave fnstcw fnstenv fnstsw for fpatan fprem fprem1 fptan frndint frstor fsave fscale fsetpm "
     "fsin fsincos fsqrt fst fstcw fstenv fstp fstsw fsub fsubp fsubr fsubrp ftst fucom fucomi fucomip fucomp fucompp fwait "
     "fxam fxch fxrstor fxrstor64 fxsave fxsave64 fxtract fyl2x fyl2xp1 getsec gf2p8affineinvqb gf2p8affineqb gf2p8mulb global "
     "group haddpd haddps hint_nop0 hint_nop1 hint_nop10 hint_nop11 hint_nop12 hint_nop13 hint_nop14 hint_nop15 hint_nop16 "
     "hint_nop17 hint_nop18 hint_nop19 hint_nop2 hint_nop20 hint_nop21 hint_nop22 hint_nop23 hint_nop24 hint_nop25 hint_nop26 "
     "hint_nop27 hint_nop28 hint_nop29 hint_nop3 hint_nop30 hint_nop31 hint_nop32 hint_nop33 hint_nop34 hint_nop35 hint_nop36 "
     "hint_nop37 hint_nop38 hint_nop39 hint_nop4 hint_nop40 hint_nop41 hint_nop42 hint_nop43 hint_nop44 hint_nop45 hint_nop46 "
     "hint_nop47 hint_nop48 hint_nop49 hint_nop5 hint_nop50 hint_nop51 hint_nop52 hint_nop53 hint_nop54 hint_nop55 hint_nop56 "
     "hint_nop57 hint_nop58 hint_nop59 hint_nop6 hint_nop60 hint_nop61 hint_nop62 hint_nop63 hint_nop7 hint_nop8 hint_nop9 hlt "
     "hreset hsubpd hsubps ibts icebp idiv idn if import imul in inc incbin incsspd incsspq insb insd insertps insertq insw "
     "into invd invept invlpg invlpga invpcid invvpid iret iretd iretq iretw ja jae jb jbe jc jcxz je jecxz jg jge jl jle jmp "
     "jmpe jna jnae jnb jnbe jnc jne jng jnge jnl jnle jno jnp jns jnz jo jp jpe jpo jrcxz js jz kadd kaddb kaddd kaddq kaddw "
     "kand kandb kandd kandn kandnb kandnd kandnq kandnw kandq kandw kmov kmovb kmovd kmovq kmovw knot knotb knotd knotq knotw "
     "kor korb kord korq kortest kortestb kortestd kortestq kortestw korw kshiftl kshiftlb kshiftld kshiftlq kshiftlw kshiftr "
     "kshiftrb kshiftrd kshiftrq kshiftrw ktest ktestb ktestd ktestq ktestw kunpck kunpckbw kunpckdq kunpckwd kxnor kxnorb "
     "kxnord kxnorq kxnorw kxor kxorb kxord kxorq kxorw lahf lar lddqu ldmxcsr lds ldtilecfg lea leave les lfence lfs lgdt lgs "
     "library lidt lkgs lldt llwpcb lmsw loadall loadall286 locals lodsb lodsd lodsq lodsw loop loope loopne loopnz loopz lsl "
     "lss ltr lwpins lwpval lzcnt maskmovdqu maskmovq maxpd maxps maxsd maxss mfence minpd minps minsd minss monitor monitorx "
     "montmul mov movapd movaps movbe movd movddup movdir64b movdiri movdq2q movdqa movdqu movhlps movhpd movhps movlhps movlpd "
     "movlps movmskpd movmskps movntdq movntdqa movnti movntpd movntps movntq movntsd movntss movq movq2dq movsb movsd movshdup "
     "movsldup movsq movss movsw movsx movsxd movupd movups movzx mpsadbw mul mulpd mulps mulsd mulss mulx mwait mwaitx neg nid "
     "nop nosplit not num o16 o32 or org orpd orps out outsb outsd outsw pabsb pabsd pabsw packssdw packsswb packusdw packuswb "
     "paddb paddd paddq paddsb paddsiw paddsw paddusb paddusw paddw palignr pand pandn pause paveb pavgb pavgusb pavgw pblendvb "
     "pblendw pclmulhqhqdq pclmulhqlqdq pclmullqhqdq pclmullqlqdq pclmulqdq pcmpeqb pcmpeqd pcmpeqq pcmpeqw pcmpestri pcmpestrm "
     "pcmpgtb pcmpgtd pcmpgtq pcmpgtw pcmpistri pcmpistrm pcommit pconfig pdep pdistib pext pextrb pextrd pextrq pextrw pf2id "
     "pf2iw pfacc pfadd pfcmpeq pfcmpge pfcmpgt pfmax pfmin pfmul pfnacc pfpnacc pfrcp pfrcpit1 pfrcpit2 pfrcpv pfrsqit1 "
     "pfrsqrt pfrsqrtv pfsub pfsubr phaddd phaddsw phaddw phminposuw phsubd phsubsw phsubw pi2fd pi2fw pinsrb pinsrd pinsrq "
     "pinsrw pmachriw pmaddubsw pmaddwd pmagw pmaxsb pmaxsd pmaxsw pmaxub pmaxud pmaxuw pminsb pminsd pminsw pminub pminud "
     "pminuw pmovmskb pmovsxbd pmovsxbq pmovsxbw pmovsxdq pmovsxwd pmovsxwq pmovzxbd pmovzxbq pmovzxbw pmovzxdq pmovzxwd "
     "pmovzxwq pmuldq pmulhriw pmulhrsw pmulhrwa pmulhrwc pmulhuw pmulhw pmulld pmullw pmuludq pmvgezb pmvlzb pmvnzb pmvzb pop "
     "popa popad popaw popcnt popf popfd popfq popfw por prefetch prefetchit0 prefetchit1 prefetchnta prefetcht0 prefetcht1 "
     "prefetcht2 prefetchw prefetchwt1 proc prologue psadbw pshufb pshufd pshufhw pshuflw pshufw psignb psignd psignw pslld "
     "pslldq psllq psllw psrad psraw psrld psrldq psrlq psrlw psubb psubd psubq psubsb psubsiw psubsw psubusb psubusw psubw "
     "pswapd ptest ptwrite punpckhbw punpckhdq punpckhqdq punpckhwd punpcklbw punpckldq punpcklqdq punpcklwd push pusha pushad "
     "pushaw pushf pushfd pushfq pushfw pvalidate pxor rcl rcpps rcpss rcr rdfsbase rdgsbase rdm rdmsrlist rdpid rdpkru rdrand "
     "rdseed rdshr rdsspd rdsspq rdtscp rep repeat repl resb resd reso resq rest resw resy resz ret retd retf retfd retfq retfw "
     "retn retnd retnq retnw retq retw rmpadjust rol ror rorx roundpd roundps roundsd roundss rsdc rsldt rsm rsqrtps rsqrtss "
     "rstorssp rsts sahf sal salc sar sarx saveprevssp sbb scasb scasd scasq scasw se section seg segment senduipi serialize "
     "seta setae setb setbe setc sete setg setge setl setle setna setnae setnb setnbe setnc setne setng setnge setnl setnle "
     "setno setnp setns setnz seto setp setpe setpo sets setssbsy setz sfence sgdt sha1msg1 sha1msg2 sha1nexte sha1rnds4 "
     "sha256msg1 sha256msg2 sha256rnds2 shl shld shlx shr shrd shrx shufpd shufps sidt skinit sldt slwpcb smi smint smintold "
     "smsw split sqrtpd sqrtps sqrtsd sqrtss stac stc std stgi sti stmxcsr stosb stosd stosq stosw strlen sttilecfg stui sub "
     "subpd subps subsd subss substr svdc svldt svts swapgs syscall sysenter sysexit sysret t1mskc tdpbf16ps tdpbssd tdpbsud "
     "tdpbusd tdpbuud test testui tileloadd tileloaddt1 tilerelease tilestored tilezero times tpause tzcnt tzmsk ucomisd "
     "ucomiss ud0 ud1 ud2 ud2a ud2b uiret umonitor umov umwait unpckhpd unpckhps unpcklpd unpcklps until uppercase use uses "
     "v4dpwssd v4dpwssds v4fmaddps v4fmaddss v4fnmaddps v4fnmaddss vaddpd vaddph vaddps vaddsd vaddsh vaddss vaddsubpd "
     "vaddsubps vaesdec vaesdeclast vaesenc vaesenclast vaesimc vaeskeygenassist valignd valignq vandnpd vandnps vandpd vandps "
     "vbcstnebf16ps vbcstnesh2ps vblendmpd vblendmps vblendpd vblendps vblendvpd vblendvps vbroadcastf128 vbroadcastf32x2 "
     "vbroadcastf32x4 vbroadcastf32x8 vbroadcastf64x2 vbroadcastf64x4 vbroadcasti128 vbroadcasti32x2 vbroadcasti32x4 "
     "vbroadcasti32x8 vbroadcasti64x2 vbroadcasti64x4 vbroadcastsd vbroadcastss vcmpeq_oqpd vcmpeq_oqps vcmpeq_oqsd vcmpeq_oqss "
     "vcmpeq_ospd vcmpeq_osps vcmpeq_ossd vcmpeq_osss vcmpeq_uqpd vcmpeq_uqps vcmpeq_uqsd vcmpeq_uqss vcmpeq_uspd vcmpeq_usps "
     "vcmpeq_ussd vcmpeq_usss vcmpeqpd vcmpeqps vcmpeqsd vcmpeqss vcmpfalse_oqpd vcmpfalse_oqps vcmpfalse_oqsd vcmpfalse_oqss "
     "vcmpfalse_ospd vcmpfalse_osps vcmpfalse_ossd vcmpfalse_osss vcmpfalsepd vcmpfalseps vcmpfalsesd vcmpfalsess vcmpge_oqpd "
     "vcmpge_oqps vcmpge_oqsd vcmpge_oqss vcmpge_ospd vcmpge_osps vcmpge_ossd vcmpge_osss vcmpgepd vcmpgeps vcmpgesd vcmpgess "
     "vcmpgt_oqpd vcmpgt_oqps vcmpgt_oqsd vcmpgt_oqss vcmpgt_ospd vcmpgt_osps vcmpgt_ossd vcmpgt_osss vcmpgtpd vcmpgtps "
     "vcmpgtsd vcmpgtss vcmple_oqpd vcmple_oqps vcmple_oqsd vcmple_oqss vcmple_ospd vcmple_osps vcmple_ossd vcmple_osss "
     "vcmplepd vcmpleps vcmplesd vcmpless vcmplt_oqpd vcmplt_oqps vcmplt_oqsd vcmplt_oqss vcmplt_ospd vcmplt_osps vcmplt_ossd "
     "vcmplt_osss vcmpltpd vcmpltps vcmpltsd vcmpltss vcmpneq_oqpd vcmpneq_oqps vcmpneq_oqsd vcmpneq_oqss vcmpneq_ospd "
     "vcmpneq_osps vcmpneq_ossd vcmpneq_osss vcmpneq_uqpd vcmpneq_uqps vcmpneq_uqsd vcmpneq_uqss vcmpneq_uspd vcmpneq_usps "
     "vcmpneq_ussd vcmpneq_usss vcmpneqpd vcmpneqps vcmpneqsd vcmpneqss vcmpnge_uqpd vcmpnge_uqps vcmpnge_uqsd vcmpnge_uqss "
     "vcmpnge_uspd vcmpnge_usps vcmpnge_ussd vcmpnge_usss vcmpngepd vcmpngeps vcmpngesd vcmpngess vcmpngt_uqpd vcmpngt_uqps "
     "vcmpngt_uqsd vcmpngt_uqss vcmpngt_uspd vcmpngt_usps vcmpngt_ussd vcmpngt_usss vcmpngtpd vcmpngtps vcmpngtsd vcmpngtss "
     "vcmpnle_uqpd vcmpnle_uqps vcmpnle_uqsd vcmpnle_uqss vcmpnle_uspd vcmpnle_usps vcmpnle_ussd vcmpnle_usss vcmpnlepd "
     "vcmpnleps vcmpnlesd vcmpnless vcmpnlt_uqpd vcmpnlt_uqps vcmpnlt_uqsd vcmpnlt_uqss vcmpnlt_uspd vcmpnlt_usps vcmpnlt_ussd "
     "vcmpnlt_usss vcmpnltpd vcmpnltps vcmpnltsd vcmpnltss vcmpord_qpd vcmpord_qps vcmpord_qsd vcmpord_qss vcmpord_spd "
     "vcmpord_sps vcmpord_ssd vcmpord_sss vcmpordpd vcmpordps vcmpordsd vcmpordss vcmppd vcmpph vcmpps vcmpsd vcmpsh vcmpss "
     "vcmptrue_uqpd vcmptrue_uqps vcmptrue_uqsd vcmptrue_uqss vcmptrue_uspd vcmptrue_usps vcmptrue_ussd vcmptrue_usss "
     "vcmptruepd vcmptrueps vcmptruesd vcmptruess vcmpunord_qpd vcmpunord_qps vcmpunord_qsd vcmpunord_qss vcmpunord_spd "
     "vcmpunord_sps vcmpunord_ssd vcmpunord_sss vcmpunordpd vcmpunordps vcmpunordsd vcmpunordss vcomisd vcomish vcomiss "
     "vcompresspd vcompressps vcvtdq2pd vcvtdq2ph vcvtdq2ps vcvtne2ps2bf16 vcvtneebf162ps vcvtneeph2ps vcvtneobf162ps "
     "vcvtneoph2ps vcvtneps2bf16 vcvtpd2dq vcvtpd2ph vcvtpd2ps vcvtpd2qq vcvtpd2udq vcvtpd2uqq vcvtph2dq vcvtph2pd vcvtph2ps "
     "vcvtph2psx vcvtph2qq vcvtph2udq vcvtph2uqq vcvtph2uw vcvtph2w vcvtps2dq vcvtps2pd vcvtps2ph vcvtps2qq vcvtps2udq "
     "vcvtps2uqq vcvtqq2pd vcvtqq2ph vcvtqq2ps vcvtsd2sh vcvtsd2si vcvtsd2ss vcvtsd2usi vcvtsh2sd vcvtsh2si vcvtsh2ss "
     "vcvtsh2usi vcvtsi2sd vcvtsi2sh vcvtsi2ss vcvtss2sd vcvtss2sh vcvtss2si vcvtss2usi vcvttpd2dq vcvttpd2qq vcvttpd2udq "
     "vcvttpd2uqq vcvttph2dq vcvttph2qq vcvttph2udq vcvttph2uqq vcvttph2uw vcvttph2w vcvttps2dq vcvttps2qq vcvttps2udq "
     "vcvttps2uqq vcvttsd2si vcvttsd2usi vcvttsh2si vcvttsh2usi vcvttss2si vcvttss2usi vcvtudq2pd vcvtudq2ph vcvtudq2ps "
     "vcvtuqq2pd vcvtuqq2ph vcvtuqq2ps vcvtusi2sd vcvtusi2sh vcvtusi2ss vcvtuw2ph vcvtw2ph vdbpsadbw vdivpd vdivph vdivps "
     "vdivsd vdivsh vdivss vdpbf16ps vdppd vdpps vendscaleph vendscalesh verr verw vexp2pd vexp2ps vexpandpd vexpandps "
     "vextractf128 vextractf32x4 vextractf32x8 vextractf64x2 vextractf64x4 vextracti128 vextracti32x4 vextracti32x8 "
     "vextracti64x2 vextracti64x4 vextractps vfcmaddcph vfcmaddcsh vfcmulcpch vfcmulcsh vfixupimmpd vfixupimmps vfixupimmsd "
     "vfixupimmss vfmadd123pd vfmadd123ps vfmadd123sd vfmadd123ss vfmadd132pd vfmadd132ph vfmadd132ps vfmadd132sd vfmadd132ss "
     "vfmadd213pd vfmadd213ph vfmadd213ps vfmadd213sd vfmadd213ss vfmadd231pd vfmadd231ph vfmadd231ps vfmadd231sd vfmadd231ss "
     "vfmadd312pd vfmadd312ps vfmadd312sd vfmadd312ss vfmadd321pd vfmadd321ps vfmadd321sd vfmadd321ss vfmaddcph vfmaddcsh "
     "vfmaddpd vfmaddps vfmaddsd vfmaddss vfmaddsub123pd vfmaddsub123ps vfmaddsub132pd vfmaddsub132ph vfmaddsub132ps "
     "vfmaddsub213pd vfmaddsub213ph vfmaddsub213ps vfmaddsub231pd vfmaddsub231ph vfmaddsub231ps vfmaddsub312pd vfmaddsub312ps "
     "vfmaddsub321pd vfmaddsub321ps vfmaddsubpd vfmaddsubps vfmsub123pd vfmsub123ps vfmsub123sd vfmsub123ss vfmsub132pd "
     "vfmsub132ph vfmsub132ps vfmsub132sd vfmsub132ss vfmsub213pd vfmsub213ph vfmsub213ps vfmsub213sd vfmsub213ss vfmsub231pd "
     "vfmsub231ph vfmsub231ps vfmsub231sd vfmsub231ss vfmsub312pd vfmsub312ps vfmsub312sd vfmsub312ss vfmsub321pd vfmsub321ps "
     "vfmsub321sd vfmsub321ss vfmsubadd123pd vfmsubadd123ps vfmsubadd132pd vfmsubadd132ph vfmsubadd132ps vfmsubadd213pd "
     "vfmsubadd213ph vfmsubadd213ps vfmsubadd231pd vfmsubadd231ph vfmsubadd231ps vfmsubadd312pd vfmsubadd312ps vfmsubadd321pd "
     "vfmsubadd321ps vfmsubaddpd vfmsubaddps vfmsubpd vfmsubps vfmsubsd vfmsubss vfmulcpch vfmulcsh vfnmadd123pd vfnmadd123ps "
     "vfnmadd123sd vfnmadd123ss vfnmadd132pd vfnmadd132ps vfnmadd132sd vfnmadd132ss vfnmadd213pd vfnmadd213ps vfnmadd213sd "
     "vfnmadd213ss vfnmadd231pd vfnmadd231ps vfnmadd231sd vfnmadd231ss vfnmadd312pd vfnmadd312ps vfnmadd312sd vfnmadd312ss "
     "vfnmadd321pd vfnmadd321ps vfnmadd321sd vfnmadd321ss vfnmaddpd vfnmaddps vfnmaddsd vfnmaddss vfnmsub123pd vfnmsub123ps "
     "vfnmsub123sd vfnmsub123ss vfnmsub132pd vfnmsub132ps vfnmsub132sd vfnmsub132ss vfnmsub213pd vfnmsub213ps vfnmsub213sd "
     "vfnmsub213ss vfnmsub231pd vfnmsub231ps vfnmsub231sd vfnmsub231ss vfnmsub312pd vfnmsub312ps vfnmsub312sd vfnmsub312ss "
     "vfnmsub321pd vfnmsub321ps vfnmsub321sd vfnmsub321ss vfnmsubpd vfnmsubps vfnmsubsd vfnmsubss vfpclasspd vfpclassph "
     "vfpclassps vfpclasssd vfpclasssh vfpclassss vfrczpd vfrczps vfrczsd vfrczss vgatherdpd vgatherdps vgatherpf0dpd "
     "vgatherpf0dps vgatherpf0qpd vgatherpf0qps vgatherpf1dpd vgatherpf1dps vgatherpf1qpd vgatherpf1qps vgatherqpd vgatherqps "
     "vgetexppd vgetexpph vgetexpps vgetexpsd vgetexpsh vgetexpss vgetmantpd vgetmantph vgetmantps vgetmantsd vgetmantsh "
     "vgetmantss vgetmaxph vgetmaxsh vgetminph vgetminsh vgf2p8affineinvqb vgf2p8affineqb vgf2p8mulb vhaddpd vhaddps vhsubpd "
     "vhsubps vinsertf128 vinsertf32x4 vinsertf32x8 vinsertf64x2 vinsertf64x4 vinserti128 vinserti32x4 vinserti32x8 "
     "vinserti64x2 vinserti64x4 vinsertps vlddqu vldmxcsr vldqqu vmaskmovdqu vmaskmovpd vmaskmovps vmaxpd vmaxps vmaxsd vmaxss "
     "vmcall vmclear vmfunc vmgexit vminpd vminps vminsd vminss vmlaunch vmload vmmcall vmovapd vmovaps vmovd vmovddup vmovdqa "
     "vmovdqa32 vmovdqa64 vmovdqu vmovdqu16 vmovdqu32 vmovdqu64 vmovdqu8 vmovhlps vmovhpd vmovhps vmovlhps vmovlpd vmovlps "
     "vmovmskpd vmovmskps vmovntdq vmovntdqa vmovntpd vmovntps vmovntqq vmovq vmovqqa vmovqqu vmovsd vmovsh vmovshdup vmovsldup "
     "vmovss vmovupd vmovups vmovw vmpsadbw vmptrld vmptrst vmread vmresume vmrun vmsave vmulpd vmulph vmulps vmulsd vmulsh "
     "vmulss vmwrite vmxoff vmxon vorpd vorps vp2intersectd vpabsb vpabsd vpabsq vpabsw vpackssdw vpacksswb vpackusdw vpackuswb "
     "vpaddb vpaddd vpaddq vpaddsb vpaddsw vpaddusb vpaddusw vpaddw vpalignr vpand vpandd vpandn vpandnd vpandnq vpandq vpavgb "
     "vpavgw vpblendd vpblendmb vpblendmd vpblendmq vpblendmw vpblendvb vpblendw vpbroadcastb vpbroadcastd vpbroadcastmb2q "
     "vpbroadcastmw2d vpbroadcastq vpbroadcastw vpclmulhqhqdq vpclmulhqlqdq vpclmullqhqdq vpclmullqlqdq vpclmulqdq vpcmov "
     "vpcmpb vpcmpd vpcmpeqb vpcmpeqd vpcmpeqq vpcmpequb vpcmpequd vpcmpequq vpcmpequw vpcmpeqw vpcmpestri vpcmpestrm vpcmpgeb "
     "vpcmpged vpcmpgeq vpcmpgeub vpcmpgeud vpcmpgeuq vpcmpgeuw vpcmpgew vpcmpgtb vpcmpgtd vpcmpgtq vpcmpgtub vpcmpgtud "
     "vpcmpgtuq vpcmpgtuw vpcmpgtw vpcmpistri vpcmpistrm vpcmpleb vpcmpled vpcmpleq vpcmpleub vpcmpleud vpcmpleuq vpcmpleuw "
     "vpcmplew vpcmpltb vpcmpltd vpcmpltq vpcmpltub vpcmpltud vpcmpltuq vpcmpltuw vpcmpltw vpcmpneqb vpcmpneqd vpcmpneqq "
     "vpcmpnequb vpcmpnequd vpcmpnequq vpcmpnequw vpcmpneqw vpcmpngtb vpcmpngtd vpcmpngtq vpcmpngtub vpcmpngtud vpcmpngtuq "
     "vpcmpngtuw vpcmpngtw vpcmpnleb vpcmpnled vpcmpnleq vpcmpnleub vpcmpnleud vpcmpnleuq vpcmpnleuw vpcmpnlew vpcmpnltb "
     "vpcmpnltd vpcmpnltq vpcmpnltub vpcmpnltud vpcmpnltuq vpcmpnltuw vpcmpnltw vpcmpq vpcmpub vpcmpud vpcmpuq vpcmpuw vpcmpw "
     "vpcomb vpcomd vpcompressb vpcompressd vpcompressq vpcompressw vpcomq vpcomub vpcomud vpcomuq vpcomuw vpcomw vpconflictd "
     "vpconflictq vpdpbssd vpdpbssds vpdpbsud vpdpbsuds vpdpbusd vpdpbusds vpdpbuud vpdpbuuds vpdpwssd vpdpwssds vperm2f128 "
     "vperm2i128 vpermb vpermd vpermi2b vpermi2d vpermi2pd vpermi2ps vpermi2q vpermi2w vpermilpd vpermilps vpermpd vpermps "
     "vpermq vpermt2b vpermt2d vpermt2pd vpermt2ps vpermt2q vpermt2w vpermw vpexpandb vpexpandd vpexpandq vpexpandw vpextrb "
     "vpextrd vpextrq vpextrw vpgatherdd vpgatherdq vpgatherqd vpgatherqq vphaddbd vphaddbq vphaddbw vphaddd vphadddq vphaddsw "
     "vphaddubd vphaddubq vphaddubw vphaddudq vphadduwd vphadduwq vphaddw vphaddwd vphaddwq vphminposuw vphsubbw vphsubd "
     "vphsubdq vphsubsw vphsubw vphsubwd vpinsrb vpinsrd vpinsrq vpinsrw vplzcntd vplzcntq vpmacsdd vpmacsdqh vpmacsdql "
     "vpmacssdd vpmacssdqh vpmacssdql vpmacsswd vpmacssww vpmacswd vpmacsww vpmadcsswd vpmadcswd vpmadd132ph vpmadd132sh "
     "vpmadd213ph vpmadd213sh vpmadd231ph vpmadd231sh vpmadd52huq vpmadd52luq vpmaddubsw vpmaddwd vpmaskmovd vpmaskmovq vpmaxsb "
     "vpmaxsd vpmaxsq vpmaxsw vpmaxub vpmaxud vpmaxuq vpmaxuw vpminsb vpminsd vpminsq vpminsw vpminub vpminud vpminuq vpminuw "
     "vpmovb2m vpmovd2m vpmovdb vpmovdw vpmovm2b vpmovm2d vpmovm2q vpmovm2w vpmovmskb vpmovq2m vpmovqb vpmovqd vpmovqw vpmovsdb "
     "vpmovsdw vpmovsqb vpmovsqd vpmovsqw vpmovswb vpmovsxbd vpmovsxbq vpmovsxbw vpmovsxdq vpmovsxwd vpmovsxwq vpmovusdb "
     "vpmovusdw vpmovusqb vpmovusqd vpmovusqw vpmovuswb vpmovw2m vpmovwb vpmovzxbd vpmovzxbq vpmovzxbw vpmovzxdq vpmovzxwd "
     "vpmovzxwq vpmsub132ph vpmsub132sh vpmsub213ph vpmsub213sh vpmsub231ph vpmsub231sh vpmuldq vpmulhrsw vpmulhuw vpmulhw "
     "vpmulld vpmullq vpmullw vpmultishiftqb vpmuludq vpnmadd132sh vpnmadd213sh vpnmadd231sh vpnmsub132sh vpnmsub213sh "
     "vpnmsub231sh vpopcntb vpopcntd vpopcntq vpopcntw vpor vpord vporq vpperm vprold vprolq vprolvd vprolvq vprord vprorq "
     "vprorvd vprorvq vprotb vprotd vprotq vprotw vpsadbw vpscatterdd vpscatterdq vpscatterqd vpscatterqq vpshab vpshad vpshaq "
     "vpshaw vpshlb vpshld vpshldd vpshldq vpshldvd vpshldvq vpshldvw vpshldw vpshlq vpshlw vpshrdd vpshrdq vpshrdvd vpshrdvq "
     "vpshrdvw vpshrdw vpshufb vpshufbitqmb vpshufd vpshufhw vpshuflw vpsignb vpsignd vpsignw vpslld vpslldq vpsllq vpsllvd "
     "vpsllvq vpsllvw vpsllw vpsrad vpsraq vpsravd vpsravq vpsravw vpsraw vpsrld vpsrldq vpsrlq vpsrlvd vpsrlvq vpsrlvw vpsrlw "
     "vpsubb vpsubd vpsubq vpsubsb vpsubsw vpsubusb vpsubusw vpsubw vpternlogd vpternlogq vptest vptestmb vptestmd vptestmq "
     "vptestmw vptestnmb vptestnmd vptestnmq vptestnmw vpunpckhbw vpunpckhdq vpunpckhqdq vpunpckhwd vpunpcklbw vpunpckldq "
     "vpunpcklqdq vpunpcklwd vpxor vpxord vpxorq vrangepd vrangeps vrangesd vrangess vrcp14pd vrcp14ps vrcp14sd vrcp14ss "
     "vrcp28pd vrcp28ps vrcp28sd vrcp28ss vrcpph vrcpps vrcpsh vrcpss vreducepd vreduceph vreduceps vreducesd vreducesh "
     "vreducess vrndscalepd vrndscaleps vrndscalesd vrndscaless vroundpd vroundps vroundsd vroundss vrsqrt14pd vrsqrt14ps "
     "vrsqrt14sd vrsqrt14ss vrsqrt28pd vrsqrt28ps vrsqrt28sd vrsqrt28ss vrsqrtph vrsqrtps vrsqrtsh vrsqrtss vscalefpd vscalefph "
     "vscalefps vscalefsd vscalefsh vscalefss vscatterdpd vscatterdps vscatterpf0dpd vscatterpf0dps vscatterpf0qpd "
     "vscatterpf0qps vscatterpf1dpd vscatterpf1dps vscatterpf1qpd vscatterpf1qps vscatterqpd vscatterqps vsha512msg1 "
     "vsha512msg2 vsha512rnds2 vshuff32x4 vshuff64x2 vshufi32x4 vshufi64x2 vshufpd vshufps vsm3msg1 vsm3msg2 vsm3rnds2 vsm4key4 "
     "vsm4rnds4 vsqrtpd vsqrtph vsqrtps vsqrtsd vsqrtsh vsqrtss vstmxcsr vsubpd vsubph vsubps vsubsd vsubsh vsubss vtestpd "
     "vtestps vucomisd vucomish vucomiss vunpckhpd vunpckhps vunpcklpd vunpcklps vxorpd vxorps vzeroall vzeroupper warning "
     "wbinvd wbnoinvd while wrfsbase wrgsbase wrmsrlist wrmsrns wrpkru wrshr wrssd wrssq wrt wrussd wrussq xabort xadd xbegin "
     "xbts xchg xcryptcbc xcryptcfb xcryptctr xcryptecb xcryptofb xend xgetbv xlat xlatb xor xorpd xorps xresldtrk xrstor "
     "xrstor64 xrstors xrstors64 xsave xsave64 xsavec xsavec64 xsaveopt xsaveopt64 xsaves xsaves64 xsetbv xsha1 xsha256 xstore "
     "xsusldtrk xtest"sv, 
     "bits byte cdecl dhword dqword dword far fastcall hword int near none pascal qword short stdcall str tword word"sv, 5},
    {"AutoHotkey", "autohotkey", "ahk"sv, ";", "/*", "*/", "\"", "", 
     "ahk_class ahk_exe ahk_group ahk_id ahk_pid and break continue critical exit exitapp false gosub goto new not onexit or "
     "pause return setbatchlines settimer suspend thread throw true until"sv, "", 5},
    {"Beancount", "beancount", "beancount"sv, ";", "", "", "\"", "", 
     "AND AS ASC BALANCES BETWEEN BY CREATE DESC DISTINCT FALSE FROM GROUP HAVING IN INSERT INTO IS JOURNAL LIMIT NOT NULL OR "
     "ORDER PIVOT PRINT SELECT TABLE TRUE USING WHERE"sv, "", 4},
    {"Ledger", "ledger", "ledger"sv, ";", "", "", "\"", "", "account alias apply assert bucket capture check comment commodity define end include payee tag test year"sv, "", 4},
    {"Prolog", "prolog", "pro prolog"sv, "%", "/*", "*/", "\"'", "", 
     "abolish append arg asserta assertz at_end_of_stream atom atom_chars atom_codes atom_concat atom_length atomic bagof call "
     "catch char_code char_conversion clause close compound copy_term current_char_conversion current_input current_op "
     "current_output current_predicate current_prolog_flag dynamic fail findall flush_output functor get_byte get_char get_code "
     "halt is meta_predicate module multifile nl nonvar number_chars number_codes once op open peek_byte peek_char peek_code "
     "put_byte put_char put_code read read_term repeat retract set_input set_output set_prolog_flag set_stream_position setof "
     "stream_property sub_atom throw true unify_with_occurs_check var write write_canonical write_term writeq"sv, "float integer number"sv, 4},
    {"Mermaid", "mermaid", "mmd mermaid"sv, "%%", "", "", "\"", "", 
     "activate actor addboundarytag addelementtag addpersontag addreltag addsystemtag alt and architecture-beta as autonumber "
     "axisformat bar birel boundary box branch c4component c4container c4deployment c4dynamic checkout cherry-pick class "
     "classdef classdiagram click commit component component_ext componentdb componentdb_ext componentqueue componentqueue_ext "
     "container container_boundary container_ext containerdb containerdb_ext containerqueue containerqueue_ext contains copies "
     "critical dateformat deactivate deployment_node derives designconstraint direction docref element else end "
     "enterprise_boundary erdiagram excludes fk flowchart for functionalrequirement gantt gitgraph graph group hide_stereotype "
     "id in interfacerequirement journey junction label layout_landscape layout_left_right layout_top_down layout_with_legend "
     "line loop merge mindmap namespace node node_l node_r note o-- opt order par participant performancerequirement person "
     "person_ext physicalrequirement pie pk quadrant- quadrantchart rect refines rel rel_d rel_down rel_l rel_left rel_r "
     "rel_right rel_u rel_up relindex requirement requirementdiagram risk satisfies section sequencediagram service shape "
     "show_legend state statediagram statediagram-v2 subgraph system system_boundary system_ext systemdb systemdb_ext "
     "systemqueue systemqueue_ext tag tickinterval title todaymarker traces type uk updateelementstyle updaterelstyle verifies "
     "verifymethod x-axis xychart xychart-beta y-axis"sv, "map option text"sv, 13},
    {"Kconfig", "kconfig", "/Kconfig"sv, "#", "", "", "\"'", "", "choice comment config endchoice endif endmenu if mainmenu menu menuconfig source"sv, "@kconfigConfigOptions bool boolean def_bool default hex int optional prompt range select string tristate"sv, 4},
    {"Snakemake", "snakemake", "smk snakefile /Snakefile"sv, "#", "", "", "\"'", "python", 
     "rule checkpoint input output params threads resources shell run script notebook wrapper cwl log benchmark message "
     "wildcard_constraints localrules ruleorder configfile config include workdir module use onstart onsuccess onerror conda "
     "container singularity envmodules priority version group retries cache shadow handover expand rules checkpoints wildcards "
     "temp protected directory touch pipe ancient localrule report"sv, "", 4},
};

// Files of a language that has a mode, by names that mode isn't told of: the mode, and the files.
constexpr Also kAlso[] = {
    {"antlr-mode", "cnc gco gcode"sv},
    {"asm-mode", "a51 nas nasm x68 objdump c-objdump cppobjdump c++-objdump c++objdump cpp-objdump cxx-objdump d-objdump"sv},
    {"awk-mode", "auk gawk mawk nawk"sv},
    {"bibtex-mode", "bibtex"sv},
    {"c++-mode", "cp tcc hip pcc c++m mxx hppm hxxm"sv},
    {"c-mode", "cats idc swg swig cl opencl upc xbm pgc ocl"sv},
    {"conf-colon-mode", "/Procfile ics ical vcf"sv},
    {"conf-javaprop-mode", "hocon"sv},
    {"conf-space-mode", "apacheconf vhost /.htaccess nginx nginxconf cksums"sv},
    {"conf-toml-mode", "/Gopkg.lock /mise.local.lock /mise.lock"sv},
    {"conf-unix-mode", 
     "/_curlrc gitconfig /.gitmodules /.tgitconfig cnf container dof frm lektorproject prefs /.buckconfig /.codespellrc "
     "/.gitreview /.perlcriticrc /HOSTS /hosts /pylintrc /vlcrc /inputrc OutJob PcbDoc PrjPCB SchDoc /.astylerc "
     "/.browserslistrc /browserslist /crontab cylc /suite.rc dircolors /.dir_colors /.dircolors /DIR_COLORS /_dir_colors "
     "/_dircolors /dir_colors gtkrc /gtkrc /gtkrc-2.0 /.indent.pro nanorc /.nanorc /nanorc /.ackrc /.ert-runner /.perltidyrc "
     "/.rspec /.yardopts /ackrc /mocha.opts pc /_redirects /.shellcheckrc /ssh-config /ssh_config /sshconfig /sshconfig.snip "
     "/sshd-config /sshd_config /.tm_properties /torrc sln pc.in mtl obj spdx device scope swap irunargs xrunargs"sv},
    {"conf-windows-mode", "url sfv"sv},
    {"csharp-mode", "cake csx linq"sv},
    {"css-mode", "cassius lucius"sv},
    {"diff-mode", "darcspatch dpatch"sv},
    {"dns-mode", "arpa"sv},
    {"dsssl-mode", "asl"sv},
    {"eemacs--yaml-ts-mode-or-small", 
     "mir reek rviz sublime-syntax syntax yaml-tmlanguage yaml.sed /glide.lock /pixi.lock /yarn.lock cwl ksy lkml lookml raml "
     "anim asset mat meta prefab unity wlt"sv},
    {"eemacs-ada-mode", "pad"sv},
    {"eemacs-agda-mode", "lagda"sv},
    {"eemacs-asciidoc-mode", "adoc asciidoc"sv},
    {"eemacs-autohotkey-mode", "ah1 ah2 ahkl"sv},
    {"eemacs-bicep-mode", "bicepparam"sv},
    {"eemacs-cabal-mode", "/cabal.project"sv},
    {"eemacs-clojure-mode", "boot cl2 cljs.hl cljscm cljx hic"sv},
    {"eemacs-coffeescript-mode", "_coffee cjsx iced /Cakefile"sv},
    {"eemacs-cypher-mode", "cyp"sv},
    {"eemacs-cython-mode", "pxi"sv},
    {"eemacs-dockerfile-mode", "/Earthfile"sv},
    {"eemacs-erlang-mode", "app app.src es xrl yrl /rebar.config /rebar.config.lock /rebar.lock"sv},
    {"eemacs-fennel-mode", "fnlm"sv},
    {"eemacs-fsharp-mode", "fsscript"sv},
    {"eemacs-gemtext-mode", "gmi"sv},
    {"eemacs-glsl-mode", "fp frg fshader geo glslf glslv gshader shader vrx vs vshader mesh task rint rahit rcall"sv},
    {"eemacs-gnuplot-mode", "gnu plot"sv},
    {"eemacs-go-mode", "gno gop"sv},
    {"eemacs-gomod-mode", "/go.sum /go.work.sum"sv},
    {"eemacs-groovy-mode", "grt gtpl jenkinsfile nextflow gremlin"sv},
    {"eemacs-haskell-mode", "hs-boot chs lhs daml"sv},
    {"eemacs-haxe-mode", "hxsl"sv},
    {"eemacs-hlsl-mode", "flux cginc usf ush fxsub"sv},
    {"eemacs-idris-mode", "lidr"sv},
    {"eemacs-ignore-mode", 
     "/.agignore /.aiexclude /.aiignore /.atomignore /.babelignore /.bzrignore /.ckignore /.clang-format-ignore "
     "/.coffeelintignore /.cursorignore /.cvsignore /.easignore /.eleventyignore /.elpaignore /.eslint-ignore "
     "/.markdownlintignore /.nodemonignore /.nxignore /.rgignore /.stow-local-ignore /.stylelintignore /.vercelignore "
     "/.vscodeignore /gitignore-global /gitignore_global /.git-blame-ignore-revs"sv},
    {"eemacs-just-mode", "justfile"sv},
    {"eemacs-kotlin-mode", "ktm"sv},
    {"eemacs-lean-mode", "hlean"sv},
    {"eemacs-ledger-mode", "hledger journal"sv},
    {"eemacs-mail-view-mode", "eml mbox"sv},
    {"eemacs-markdown-mode", "litcoffee rmd qmd livemd mdown mdwn mkd mkdn mkdown ronn workbook /contents.lr udn dj djot"sv},
    {"eemacs-meson-mode", ""sv},
    {"eemacs-nim-mode", "nimrod"sv},
    {"eemacs-nushell-mode", "/Nukefile"sv},
    {"eemacs-ocaml-mode", "eliom eliomi ml4 fun sig"sv},
    {"eemacs-php-mode", "hack hhi nasl pwn sma aw ctp phpt /Phakefile pov sp"sv},
    {"eemacs-powershell-mode", "pssc"sv},
    {"eemacs-puppet-mode", "/Modulefile"sv},
    {"eemacs-r-mode", "rd rhistory rsx /.Rapp.history /.Rhistory /.Rprofile /expr-dist"sv},
    {"eemacs-racket-mode", "rktd rktl scrbl"sv},
    {"eemacs-raku-mode", "6pl 6pm nqp p6 p6l p6m pl6 pm6 rakudoc pod6"sv},
    {"eemacs-rdoc-mode", "rdoc"sv},
    {"eemacs-rust-mode", "rsh"sv},
    {"eemacs-scala-mode", "kojo mill"sv},
    {"eemacs-starlark-mode", "/WORKSPACE.bzlmod workspace bzlmod"sv},
    {"eemacs-terraform-mode", "tofu workflow"sv},
    {"eemacs-textile-mode", "textile"sv},
    {"eemacs-typescript-mode", "ets gts"sv},
    {"eemacs-typescriptreact-mode", "tsrx"sv},
    {"eemacs-vala-mode", "vapi"sv},
    {"eemacs-wikitext-mode", "mediawiki wiki wikitext creole"sv},
    {"eemacs-yaml-mode", "toon"sv},
    {"emacs-lisp-mode", "emacs /.abbrev_defs /Cask /Eask /abbrev_defs"sv},
    {"f90-mode", "ftn pfo"sv},
    {"fortran-mode", "f77 fpp"sv},
    {"java-mode", "jav jsh aj pde"sv},
    {"js-json-mode", 
     "4DForm 4DProject ice JSON-tmLanguage mcmeta sarif slnlaunch tact tfstate tfstate.backup topojson webapp yy yyp "
     "/.all-contributorsrc /.arcconfig /.autorc /.c8rc /.htmlhintrc /.imgbotconfig /.nycrc /.releaserc /.secrets.baseline "
     "/.tern-config /.tern-project /.watchmanconfig /MODULE.bazel.lock /Package.resolved /Pipfile.lock /bun.lock /deno.lock "
     "/mcmod.info code-snippets hujson sublime-build sublime-color-scheme sublime-commands sublime-completions sublime-keymap "
     "sublime-macro sublime-menu sublime-mousemap sublime-project sublime-settings sublime-theme sublime-workspace "
     "sublime_metrics sublime_session /.jscsrc /.jshintrc /.jslintrc epj /Notebook maxpat maxhelp maxproj mxt avpr uplugin "
     "uproject"sv},
    {"js-mode", 
     "_js bones es6 jake javascript jsb jscad jsfl jslib jspre jss njs pac sjs ssjs xsjs xsjslib /Jakefile cy gjs snap pegjs "
     "peggy /installscript.qs /toolchain_installscript.qs julius"sv},
    {"latex-mode", "aux bbx cbx lbx mkii mkiv mkvi ctl Dsr"sv},
    {"less-css-mode", "mss"sv},
    {"lisp-mode", "ny podsl sexp"sv},
    {"lua-mode", "fcgi p8 pd_lua rbxs /.luacheckrc"sv},
    {"makefile-gmake-mode", "mak mkfile /Kbuild /Makefile.boot /Makefile.pc /makefile.sco /mkfile /m3overrides"sv},
    {"markdown-mode", "apib svx"sv},
    {"mhtml-mode", 
     "blade ect ejs.t jst gohtml gotmpl tmpl hta xht erb.deface rhtml asax ascx ashx asmx aspx axd cfm cfml edge ftl ftlh gsp "
     "ecr jte kit latte marko mtml riot vto volt tag myt eta master hamlet tera tt tt2 vm lspx polly"sv},
    {"nroff-mode", "roff 1in 1m 1x 3in 3m 3p 3pm 3qt 3x mdoc rno tmac /eqnrc /mmn /mmt /troffrc /troffrc-end"sv},
    {"nxml-mode", 
     "mps mpl msd lvproj lvclass lvlib glyphs owl adml admx ant axaml axml builds ccproj ccxml clixml cproject cscfg csdef csl "
     "ct depproj dita ditamap ditaval dotsettings filters gmx grxml gst hzp icls ivy jelly jsproj mdpolicy meta4 mjml mxml "
     "natvis ndproj nproj odd osm pkgproj proj ps1xml psc1 pt pubxml qhelp rbxmx rdf rss scxml sfproj shproj srdf "
     "sublime-snippet sw tml ux vsixmanifest vssettings vstemplate vxml wixproj wsb wsf wxi wxl x3d xacro xmi xmp xproj xsd "
     "xspec xul zcml /.classpath /.cproject /.project /Settings.StyleCop stTheme tmCommand tmLanguage tmPreferences tmSnippet "
     "tmTheme xsp-config xsp.metadata xpl xproc dae kid sitemap vcproj ilproj rdl rdlc myapp webinfo cdxml poml"sv},
    {"octave-mode", "matlab"sv},
    {"pascal-mode", "dfm lpr pascal"sv},
    {"perl-mode", "cgi ph plx /.latexmkrc /Rexfile /ack /cpanfile /latexmkrc"sv},
    {"prolog-mode", "yap"sv},
    {"ps-mode", "epsi pfa"sv},
    {"python-mode", 
     "gyp gypi lmi py3 pyde pyp pyt rpy tac vpy wsgi xpy /.gclient /DEPS snakefile eb gn gni /.gn numpy numpyw numsc sage "
     "sagews sconstruct sconscript rules"sv},
    {"ruby-mode", 
     "builder eye god pluginspec prawn rbi rbuild rbx ruby watchr /.irbrc /.pryrc /.simplecov /Appraisals /Buildfile "
     "/Deliverfile /Jarfile /Mavenfile /Snapfile /Steepfile /buildfile druby duby mirah treetop /rake"sv},
    {"scheme-mode", "brd kicad_sch kicad_sym sps"sv},
    {"sh-mode", 
     "command pacscript sbatch slurm tmux tool zsh-theme /.bash_aliases /.bash_functions /.flaskenv /9fs /bash_aliases "
     "/bash_logout /bash_profile /bashrc /cshrc /gradlew /kshrc /login /man /mvnw /profile /xinitrc /xsession /zlogin /zlogout "
     "/zprofile /zshenv /zshrc tcsh sh-session bash_login bash_logout bash_profile bashrc zshenv zlogin zlogout zprofile zshrc "
     "pkgbuild ab kaem"sv},
    {"sql-mode", "pls bdy fnc pck pkb pks plb prc spc tpb tps trg vw udf viw db2 dql"sv},
    {"tcl-mode", "adp sdc tm /owh /starfield glf"sv},
    {"text-mode", 
     "/COPYING /LICENSE /LICENCE /COPYRIGHT /UNLICENSE /INSTALL /AUTHORS /CONTRIBUTORS /README /TODO /NOTICE /PATENTS /THANKS "
     "/CHANGES /HISTORY /CITATION /CITATIONS /FONTLOG /readme.1st"sv},
    {"verilog-mode", "veo vg"sv},
    {"vhdl-mode", "vhf vhi vho vhs vht vhw"sv},
};
