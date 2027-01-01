// eemacs::core — every language the editor colours by itself: which files are
// its, what it is called (a mode's id, the word after ```), and the table the
// lexer reads it by.  Emacs's own modes colour their files once they are up;
// this is the first frame, the languages Emacs has no mode for
// (lisp/code/eemacs-languages.el), and the code in a Markdown page or a hover
// card.

#include "languages.hpp"

#include <eemacs/core/language_words.hpp>

#include <algorithm>
#include <array>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>

namespace eemacs::core {

namespace {

namespace ed = mayag::editor;

/// "a b c" → {"a", "b", "c"} (views into the literal).
[[nodiscard]] std::vector<std::string_view> words(std::string_view all) {
    std::vector<std::string_view> out;
    for (std::size_t i = 0; i < all.size();) {
        while (i < all.size() && (all[i] == ' ' || all[i] == '\n')) ++i;
        std::size_t j = i;
        while (j < all.size() && all[j] != ' ' && all[j] != '\n') ++j;
        if (j > i) out.push_back(all.substr(i, j - i));
        i = j;
    }
    return out;
}

/// Which files are a language's, and its names: the first is its id.  FILES are
/// endings, "/Name" for a whole file name, "/Name*" for one that begins so.
struct Row {
    Lang             lang;
    std::string_view names;
    std::string_view files;
};

constexpr Row kRows[] = {
    {Lang::cmake, "cmake", "cmake /CMakeLists.txt"},
    {Lang::cpp, "cpp c++ cxx cc hpp", "cpp hpp cc hh cxx h hxx inl ixx cppm ccm cxxm mpp tpp ipp txx ino cu cuh metal ispc"},
    {Lang::c, "c", "c"},
    {Lang::elisp, "elisp emacs-lisp el", "el eld emacs /*scratch*"},
    {Lang::python, "python py python3 starlark cython mojo",
     "py pyi pyw pyx pxd bzl star bazel mojo vy xsh /BUILD /WORKSPACE /Tiltfile /SConstruct /SConscript /wscript /BUCK"},
    {Lang::rust, "rust rs ron", "rs ron"},
    {Lang::shell, "shell sh bash zsh console",
     "sh bash zsh ksh ebuild eclass bats /PKGBUILD /APKBUILD /.bashrc /.zshrc /.profile /.bash_profile /.zprofile /.zshenv /.bash_aliases /.xinitrc /.envrc"},
    {Lang::json, "json jsonc json5",
     "json jsonc json5 jsonl ndjson geojson webmanifest ipynb code-workspace har avsc tsbuildinfo jsonld gltf "
     "/.prettierrc /.eslintrc /.babelrc /.swcrc /.stylelintrc /flake.lock /composer.lock"},
    {Lang::markdown, "markdown md", "md markdown mdx mkd"},
    {Lang::go, "go golang", "go"},
    {Lang::typescript, "typescript ts javascript js qml", "ts js mjs cjs mts cts es6 qml qbs"},
    {Lang::tsx, "typescriptreact tsx jsx javascriptreact", "tsx jsx"},
    {Lang::toml, "toml", "toml /Cargo.lock /poetry.lock /uv.lock /pdm.lock /Pipfile"},
    {Lang::yaml, "yaml yml", "yaml yml sls cff /.clang-format /.clang-tidy /.clangd /pubspec.lock /.condarc /.gemrc"},
    {Lang::dockerfile, "dockerfile docker", "dockerfile /Dockerfile* /Containerfile* /Earthfile"},
    {Lang::makefile, "makefile make", "mk mak /Makefile* /makefile /GNUmakefile"},
    {Lang::config, "config conf ini",
     "conf cfg ini cnf env properties service socket timer mount target desktop gitconfig editorconfig automount path slice "
     "network netdev link npmrc yarnrc gitmodules gitattributes tool-versions pylintrc flake8 coveragerc curlrc wgetrc hgrc "
     "inputrc /.env* /Caddyfile"},

    {Lang::java, "java", "java jav"},
    {Lang::csharp, "csharp c# cs vala", "cs csx vala vapi"},
    {Lang::kotlin, "kotlin kt", "kt kts"},
    {Lang::swift, "swift", "swift"},
    {Lang::php, "php", "php phtml php5 phps"},
    {Lang::zig, "zig", "zig zon"},
    {Lang::scala, "scala", "scala sc sbt"},
    {Lang::dart, "dart", "dart"},
    {Lang::groovy, "groovy gradle nextflow", "groovy gradle gvy nf /Jenkinsfile"},
    {Lang::proto, "proto protobuf", "proto"},
    {Lang::glsl, "glsl hlsl", "glsl vert frag comp geom tesc tese hlsl hlsli fx fxh vsh fsh rgen rchit rmiss"},
    {Lang::wgsl, "wgsl", "wgsl"},
    {Lang::solidity, "solidity", "sol"},
    {Lang::fsharp, "fsharp f#", "fs fsx fsi"},
    {Lang::d, "d dlang", "d di"},
    {Lang::odin, "odin", "odin"},
    {Lang::objc, "objc objective-c objective-c++ objectivec", "m mm"},
    {Lang::css, "css", "css"},
    {Lang::scss, "scss less sass stylus", "scss less sass styl"},
    {Lang::html, "html vue svelte astro",
     "html htm xhtml vue svelte astro erb hbs handlebars mustache njk twig liquid ejs cshtml razor jsp heex"},
    {Lang::xml, "xml svg",
     "xml xsd xsl xslt svg plist csproj vbproj fsproj vcxproj props targets xaml storyboard xib resx nuspec wsdl rss atom kml gpx "
     "ui qrc glade iml xlf xliff urdf launch fxml wxs dtd"},
    {Lang::ruby, "ruby rb",
     "rb rbw rake gemspec ru podspec thor jbuilder /Gemfile /Rakefile /Vagrantfile /Podfile /Brewfile /Fastfile /Appfile "
     "/Dangerfile /Guardfile /Berksfile /Capfile"},
    {Lang::crystal, "crystal", "cr"},
    {Lang::perl, "perl", "pl pm t pod psgi"},
    {Lang::raku, "raku perl6", "raku rakumod rakutest p6 pm6"},
    {Lang::r, "r", "r R /.Rprofile"},
    {Lang::julia, "julia", "jl"},
    {Lang::elixir, "elixir", "ex exs"},
    {Lang::nim, "nim", "nim nims nimble"},
    {Lang::powershell, "powershell pwsh ps", "ps1 psm1 psd1"},
    {Lang::fish, "fish", "fish"},
    {Lang::nix, "nix", "nix"},
    {Lang::hcl, "terraform hcl tf", "tf tfvars hcl nomad"},
    {Lang::graphql, "graphql gql", "graphql gql graphqls"},
    {Lang::gdscript, "gdscript", "gd"},
    {Lang::haskell, "haskell hs elm purescript idris agda", "hs lhs hsc elm purs idr agda"},
    {Lang::lean, "lean lean4", "lean"},
    {Lang::lua, "lua luau", "lua luau rockspec nse wlua"},
    {Lang::sql, "sql postgres postgresql mysql plsql sqlite", "sql psql pgsql plsql ddl dml hql mysql"},
    {Lang::ada, "ada", "adb ads ada gpr"},
    {Lang::clojure, "clojure clj", "clj cljs cljc cljd edn"},
    {Lang::lisp, "lisp scheme racket fennel common-lisp hy", "scm ss rkt lisp cl lsp asd sld fnl hy"},
    {Lang::erlang, "erlang erl", "erl hrl escript /rebar.config"},
    {Lang::ocaml, "ocaml sml standard-ml", "ml mli mll mly sml"},
    {Lang::llvm, "llvm", "ll"},
    {Lang::wat, "wat wasm wast", "wat wast"},
    {Lang::gleam, "gleam", "gleam"},
    {Lang::tex, "tex latex bibtex", "tex sty cls bib ltx dtx"},
    {Lang::typst, "typst", "typ"},
    {Lang::ignore, "ignore gitignore requirements",
     "gitignore dockerignore npmignore eslintignore prettierignore hgignore ignore /CODEOWNERS /requirements.txt "
     "/requirements-dev.txt /constraints.txt"},

    // No table of its own: by how it writes a comment.  (lisp/code/eemacs-languages.el gives each its mode.)
    {Lang::code_slash, "code-slash thrift haxe jsonnet cue carbon prisma kdl verilog bicep pkl hare rescript reason move cairo "
                       "circom noir slint smithy flatbuffers avro tablegen devicetree koka pony chapel ballerina apex "
                       "actionscript cypher dot gomod",
     "thrift hx jsonnet libsonnet cue carbon prisma kdl v sv svh bicep pkl ha res resi re rei move cairo circom nr slint "
     "smithy fbs avdl td dts dtsi kk pony chpl bal apex trigger as cypher dot gv /go.mod /go.work /go.sum"},
    {Lang::code_hash, "code-hash just meson coffeescript nushell tcl awk capnp ninja jq rego puppet wdl roc http hurl gnuplot kconfig janet",
     "tcl awk coffee nu just capnp ninja jq rego pp wdl roc http rest hurl gp plt gnuplot janet /justfile /Justfile /.justfile "
     "/meson.build /meson_options.txt /meson.options /Kconfig /yarn.lock"},
    {Lang::code_dash, "code-dash cabal vhdl dhall unison", "cabal vhd vhdl dhall u"},
    {Lang::code_semi, "code-semi asm assembly nasm autohotkey beancount ledger", "asm s S nasm ahk beancount ledger"},
    {Lang::code_percent, "code-percent prolog mermaid", "pro mmd mermaid"},
};

/// A row of the rest (more_languages.inc).
struct More {
    std::string_view name, id, files, line, open, close, quotes, like, words, types;
    int              flags = 0;
};
struct Also { std::string_view mode, files; };
using namespace std::string_view_literals;
#include "more_languages.inc"
constexpr std::size_t kMoreCount = std::size(kMore);

/// The words most languages share, with one way of writing a comment.
[[nodiscard]] ed::Language general(std::string_view line, std::string_view open, std::string_view close, std::string_view quotes) {
    ed::Language l;
    l.name = "Code";
    l.keywords = words(
        "abstract actor and as async await begin break case catch class companion comptime const continue data def default "
        "defer deriving do done else elif elseif elsif end enum except export extends extension extern final finally fn for "
        "foreach from fun func function guard if implements import in include init inline instance interface internal is "
        "lambda let local loop match module mut namespace new not object of open operator or override package private proc "
        "protected protocol pub public raise record repeat require rescue return sealed select static struct sub suspend "
        "switch then throw throws trait try type typealias typedef union unless until use using val var virtual when where "
        "while with yield "
        // SQL reads in capitals
        "SELECT FROM WHERE INSERT INTO UPDATE DELETE CREATE TABLE JOIN ON GROUP ORDER BY AND OR NOT AS VALUES SET LIMIT HAVING");
    l.types = words("bool boolean byte char double f32 f64 float i8 i16 i32 i64 int isize long short string u8 u16 u32 u64 uint "
                    "usize void any");
    l.constants = words("true false null nil none undefined True False None NULL nullptr");
    l.specials = words("self Self this super");
    l.line_comment = line;
    l.block_open = open;
    l.block_close = close;
    l.quotes = quotes;
    l.at_decorators = true;
    l.def_names = true;
    return l;
}

/// A language's table to fill in: its name and how it writes a comment.
[[nodiscard]] ed::Language base(std::string_view name, std::string_view line, std::string_view open = {},
                                std::string_view close = {}, std::string_view quotes = "\"'") {
    ed::Language l;
    l.name = name;
    l.line_comment = line;
    l.block_open = open;
    l.block_close = close;
    l.quotes = quotes;
    return l;
}

/// The languages a ```fence, a <script lang=".."> or a <style> names, numbered from 1 as Lang counts them.
[[nodiscard]] std::uint16_t embedded_named(std::string_view name) {
    Lang l = lang_named(name);
    if (l == Lang::elisp) l = Lang::lisp;   // (its own lexer is not a table: Lisp's reads it well)
    return l == Lang::plain || l == Lang::markdown || !language_of(l) ? std::uint16_t{0}
                                                                       : static_cast<std::uint16_t>(static_cast<std::uint16_t>(l) + 1);
}
[[nodiscard]] const ed::Language* embedded_numbered(std::uint16_t number) {
    return number == 0 ? nullptr : language_of(static_cast<Lang>(number - 1));
}
constexpr ed::Embedded embedded{&embedded_named, &embedded_numbered};

constexpr std::size_t kLangs = static_cast<std::size_t>(Lang::ignore) + 1;

/// Every table, by language (an empty name: none).
[[nodiscard]] std::array<ed::Language, kLangs> build() {
    std::array<ed::Language, kLangs> t{};
    const auto put = [&](Lang l, ed::Language table) { t[static_cast<std::size_t>(l)] = ed::detail::sorted(std::move(table)); };
    const auto like = [&](Lang l, std::string_view name) { t[static_cast<std::size_t>(l)] = ed::language_named(name); };

    like(Lang::cpp, "C++");
    like(Lang::c, "C++");
    like(Lang::python, "Python");
    like(Lang::rust, "Rust");
    like(Lang::shell, "Shell");
    like(Lang::json, "JSON");
    like(Lang::cmake, "CMake");
    like(Lang::markdown, "Markdown");
    t[static_cast<std::size_t>(Lang::markdown)].embedded = embedded;
    like(Lang::go, "Go");
    like(Lang::typescript, "TypeScript");
    like(Lang::tsx, "TSX");
    like(Lang::toml, "TOML");
    like(Lang::yaml, "YAML");
    like(Lang::dockerfile, "Dockerfile");
    like(Lang::makefile, "Makefile");
    like(Lang::config, "Config");
    put(Lang::code_slash, general("//", "/*", "*/", "\"'`"));
    put(Lang::code_hash, general("#", "", "", "\"'`"));
    put(Lang::code_dash, general("--", "{-", "-}", "\"'"));
    put(Lang::code_semi, general(";", "", "", "\""));
    put(Lang::code_percent, general("%", "", "", "\""));

    {
        auto l = base("Java", "//", "/*", "*/");
        l.keywords = words(
            "abstract assert break case catch class const continue default do else enum exports extends final finally for goto if "
            "implements import instanceof interface module native new non-sealed open opens package permits private protected "
            "provides public record requires return sealed static strictfp switch synchronized throw throws to transient "
            "transitive try uses var volatile when while with yield");
        l.types = words("boolean byte char double float int long short void");
        l.constants = words("true false null");
        l.specials = words("this super");
        l.at_decorators = l.triple_quotes = l.def_names = true;
        put(Lang::java, l);
    }
    {
        auto l = base("C#", "//", "/*", "*/");
        l.keywords = words(
            "abstract add and as ascending async await break by case catch checked class const continue default delegate descending "
            "do else enum equals event explicit extern file finally fixed for foreach from get global goto group if implicit in init "
            "interface internal into is join let lock managed nameof namespace new not notnull on operator or orderby out override "
            "params partial private protected public readonly record ref remove required return scoped sealed select set sizeof "
            "stackalloc static struct switch throw try typeof unchecked unmanaged unsafe using virtual volatile when where while "
            "with yield");
        l.types = words("bool byte char decimal double dynamic float int long nint nuint object sbyte short string uint ulong "
                        "ushort var void");
        l.constants = words("true false null");
        l.specials = words("this base value");
        l.hash_preproc = l.def_names = true;
        l.string_prefixes = "$@";   // $"{x}", @"C:\dir"
        put(Lang::csharp, l);
    }
    {
        auto l = base("Kotlin", "//", "/*", "*/");
        l.keywords = words(
            "abstract actual annotation as break by catch class companion const constructor continue crossinline data delegate do "
            "dynamic else enum expect external final finally for fun get if import in infix init inline inner interface internal "
            "is lateinit noinline object open operator out override package private protected public reified return sealed set "
            "suspend tailrec throw try typealias val value var vararg when where while");
        l.constants = words("true false null");
        l.specials = words("this super it field");
        l.at_decorators = l.triple_quotes = l.nested_comments = l.def_names = true;
        l.interpolation = "${";
        l.interpolating = "\"";
        l.dollar_names = true;
        put(Lang::kotlin, l);
    }
    {
        auto l = base("Swift", "//", "/*", "*/", "\"");
        l.keywords = words(
            "actor any as associatedtype async await borrowing break case catch class consuming continue convenience default defer "
            "deinit didSet do dynamic else enum extension fallthrough fileprivate final for func get guard if import in indirect "
            "infix init inout internal is isolated lazy let macro mutating nonisolated nonmutating open operator optional override "
            "postfix precedencegroup prefix private protocol public repeat required rethrows return set some static struct "
            "subscript switch throw throws try typealias unowned var weak where while willSet");
        l.constants = words("true false nil");
        l.specials = words("self Self super");
        l.hash_preproc = l.at_decorators = l.triple_quotes = l.nested_comments = l.def_names = true;
        l.interpolation = "\\(";
        l.interpolating = "\"";
        l.hash_strings = true;
        put(Lang::swift, l);
    }
    {
        auto l = base("PHP", "//", "/*", "*/", "\"'`");
        l.keywords = words(
            "abstract and array as break callable case catch class clone const continue declare default do echo else elseif empty "
            "enddeclare endfor endforeach endif endswitch endwhile enum extends final finally fn for foreach from function global "
            "goto if implements include include_once instanceof insteadof interface isset list match namespace new or print "
            "private protected public readonly require require_once return static switch throw trait try unset use var while xor "
            "yield");
        l.types = words("bool int float string void mixed never object iterable");
        l.constants = words("true false null TRUE FALSE NULL");
        l.specials = words("self parent");
        l.hash_attributes = l.dollar_vars = l.def_names = true;
        l.line_comment2 = "#";
        l.heredocs = 2;   // <<<EOT and <<<'EOT'
        l.interpolation = "{$";
        l.interpolating = "\"";
        l.dollar_names = true;
        put(Lang::php, l);
    }
    {
        auto l = base("Zig", "//");
        l.keywords = words(
            "addrspace align allowzero and anyframe anytype asm async await break callconv catch comptime const continue defer else "
            "enum errdefer error export extern fn for if inline linksection noalias noinline nosuspend opaque or orelse packed pub "
            "resume return struct suspend switch test threadlocal try union unreachable usingnamespace var volatile while");
        l.types = words("bool void noreturn type anyerror anyopaque comptime_int comptime_float f16 f32 f64 f80 f128 i8 i16 i32 i64 "
                        "i128 isize u1 u8 u16 u32 u64 u128 usize c_char c_short c_int c_uint c_long c_ulong c_longlong");
        l.constants = words("true false null undefined");
        l.at_decorators = l.def_names = true;
        l.line_string = "\\\\";
        put(Lang::zig, l);
    }
    {
        auto l = base("Scala", "//", "/*", "*/", "\"");
        l.keywords = words(
            "abstract case catch class def derives do else end enum export extends extension final finally for given if implicit "
            "import infix inline lazy match new object opaque open override package private protected return sealed then throw "
            "trait transparent try type using val var while with yield");
        l.constants = words("true false null");
        l.specials = words("this super");
        l.at_decorators = l.triple_quotes = l.char_ticks = l.nested_comments = l.def_names = true;
        l.interpolation = "${";   // in s"..", f".." and raw"..": a plain ".." holds none
        l.string_prefixes = "sfraw";
        l.dollar_names = true;
        put(Lang::scala, l);
    }
    {
        auto l = base("Dart", "//", "/*", "*/");
        l.keywords = words(
            "abstract as assert async await base break case catch class const continue covariant default deferred do else enum "
            "export extends extension external factory final finally for get hide if implements import in interface is late "
            "library mixin new on operator part required rethrow return sealed set show static switch sync throw try typedef var "
            "when while with yield");
        l.types = words("bool double dynamic int num void");
        l.constants = words("true false null");
        l.specials = words("this super");
        l.at_decorators = l.triple_quotes = l.def_names = true;
        l.interpolation = "${";
        l.interpolating = "\"'";
        l.dollar_names = true;
        l.string_prefixes = "r";   // r'as written'
        put(Lang::dart, l);
    }
    {
        auto l = base("Groovy", "//", "/*", "*/");
        l.keywords = words(
            "abstract as assert break case catch class const continue def default do else enum extends final finally for goto if "
            "implements import in instanceof interface native new package private protected public return static strictfp switch "
            "synchronized throw throws trait transient try var volatile while");
        l.types = words("boolean byte char double float int long short void");
        l.constants = words("true false null");
        l.specials = words("this super it");
        l.at_decorators = l.triple_quotes = l.def_names = true;
        l.slash_regex = true;   // (its slashy strings)
        l.interpolation = "${";
        l.interpolating = "\"";
        l.dollar_names = true;
        put(Lang::groovy, l);
    }
    {
        auto l = base("Protocol Buffers", "//", "/*", "*/");
        l.keywords = words("syntax edition import weak public package option message enum service rpc returns stream oneof map "
                           "repeated optional required reserved extensions extend to max group");
        l.types = words("double float int32 int64 uint32 uint64 sint32 sint64 fixed32 fixed64 sfixed32 sfixed64 bool string bytes");
        l.constants = words("true false");
        l.def_names = true;
        put(Lang::proto, l);
    }
    {
        auto l = base("GLSL", "//", "/*", "*/", "\"");
        l.keywords = words(
            "attribute break buffer case cbuffer centroid coherent const continue default discard do else extern flat for highp if "
            "in inline inout invariant layout lowp mediump namespace noperspective out pass patch precision readonly register "
            "restrict return sample shared smooth static struct subroutine switch technique typedef uniform varying volatile while "
            "writeonly");
        l.types = words(
            "void bool int uint float double half vec2 vec3 vec4 dvec2 dvec3 dvec4 ivec2 ivec3 ivec4 uvec2 uvec3 uvec4 bvec2 bvec3 "
            "bvec4 mat2 mat3 mat4 mat2x2 mat2x3 mat2x4 mat3x2 mat3x3 mat3x4 mat4x2 mat4x3 mat4x4 sampler1D sampler2D sampler3D "
            "samplerCube sampler2DArray sampler2DShadow samplerCubeShadow isampler2D usampler2D image2D float2 float3 float4 "
            "float2x2 float3x3 float4x4 int2 int3 int4 uint2 uint3 uint4 half2 half3 half4");
        l.constants = words("true false");
        l.specials = words("gl_Position gl_FragCoord gl_FragColor gl_FragDepth gl_VertexID gl_InstanceID gl_PointSize "
                           "gl_GlobalInvocationID gl_LocalInvocationID");
        l.hash_preproc = l.def_names = true;
        put(Lang::glsl, l);
    }
    {
        auto l = base("WGSL", "//", "/*", "*/", "\"");
        l.keywords = words("alias break case const const_assert continue continuing default diagnostic discard else enable fn for "
                           "if let loop override requires return struct switch var while");
        l.types = words(
            "bool i32 u32 f32 f16 vec2 vec3 vec4 vec2f vec3f vec4f vec2i vec3i vec4i vec2u vec3u vec4u mat2x2 mat3x3 mat4x4 mat2x2f "
            "mat3x3f mat4x4f array atomic ptr sampler sampler_comparison texture_2d texture_3d texture_cube texture_depth_2d "
            "texture_storage_2d texture_2d_array texture_multisampled_2d");
        l.constants = words("true false");
        l.at_decorators = l.nested_comments = l.def_names = true;
        put(Lang::wgsl, l);
    }
    {
        auto l = base("Solidity", "//", "/*", "*/");
        l.keywords = words(
            "abstract anonymous as assembly break calldata catch constant constructor continue contract delete do else emit enum "
            "error event external fallback for function if immutable import indexed interface internal is library mapping memory "
            "modifier new override payable pragma private public pure receive return returns revert storage struct throw try type "
            "unchecked using view virtual while");
        l.types = words("address bool string bytes byte int uint int8 int16 int32 int64 int128 int256 uint8 uint16 uint32 uint64 "
                        "uint128 uint256 bytes1 bytes4 bytes8 bytes16 bytes20 bytes32 fixed ufixed");
        l.constants = words("true false wei gwei ether seconds minutes hours days weeks");
        l.specials = words("this super msg block tx require assert");
        l.def_names = true;
        put(Lang::solidity, l);
    }
    {
        auto l = base("F#", "//", "(*", "*)", "\"");
        l.keywords = words(
            "abstract and as assert base begin class default delegate do done downcast downto elif else end exception extern "
            "finally fixed for fun function global if in inherit inline interface internal lazy let match member module mutable "
            "namespace new not of open or override private public rec return select sig static struct then to try type upcast use "
            "val void when while with yield");
        l.types = words("bool byte sbyte int16 uint16 int uint int64 uint64 nativeint float float32 double single decimal char "
                        "string unit obj list array seq option");
        l.constants = words("true false null");
        l.triple_quotes = l.char_ticks = l.nested_comments = l.def_names = true;
        l.word_chars = "'";
        l.juxtaposed = true;
        l.string_prefixes = "$@";
        put(Lang::fsharp, l);
    }
    {
        auto l = base("D", "//", "/*", "*/", "\"'`");
        l.keywords = words(
            "abstract alias align asm assert auto body break case cast catch class const continue debug default delegate deprecated "
            "do else enum export extern final finally for foreach foreach_reverse function goto if immutable import in inout "
            "interface invariant is lazy macro mixin module new nothrow out override package pragma private protected public pure "
            "ref return scope shared static struct switch synchronized template throw try typeid typeof union unittest version "
            "while with");
        l.types = words("bool byte ubyte short ushort int uint long ulong cent ucent char wchar dchar float double real void size_t "
                        "string wstring dstring");
        l.constants = words("true false null");
        l.specials = words("this super");
        l.at_decorators = l.backtick_strings = l.def_names = true;
        l.block_open2 = "/+";
        l.block_close2 = "+/";
        put(Lang::d, l);
    }
    {
        auto l = base("Odin", "//", "/*", "*/", "\"'`");
        l.keywords = words(
            "align_of auto_cast bit_set break case cast context continue defer distinct do dynamic else enum fallthrough for "
            "foreign if import in map matrix not_in or_break or_continue or_else or_return package proc return size_of struct "
            "switch transmute typeid union using when where");
        l.types = words("bool b8 b16 b32 b64 int i8 i16 i32 i64 i128 uint u8 u16 u32 u64 u128 uintptr f16 f32 f64 complex64 "
                        "complex128 string cstring rune rawptr any byte");
        l.constants = words("true false nil");
        l.backtick_strings = l.nested_comments = l.def_names = true;
        put(Lang::odin, l);
    }
    {
        auto l = base("Objective-C", "//", "/*", "*/");
        l.keywords = words(
            "auto break case const continue default do else enum extern for goto if in inline inout out register restrict return "
            "sizeof static struct switch typedef union volatile while class namespace template using new delete try catch throw "
            "public private protected virtual");
        l.types = words("void char short int long float double signed unsigned bool id instancetype size_t");
        l.constants = words("true false nil Nil YES NO NULL");
        l.specials = words("self super");
        l.hash_preproc = l.at_decorators = l.def_names = true;
        put(Lang::objc, l);
    }
    for (const Lang which : {Lang::css, Lang::scss}) {
        // (a // in plain CSS is a URL's, not a comment's)
        auto l = base(which == Lang::css ? "CSS" : "SCSS", which == Lang::css ? "" : "//", "/*", "*/");
        l.keywords = words("important from to and not only or");
        l.types = words(
            "html body div span a p ul ol li h1 h2 h3 h4 h5 h6 img input button form label select option textarea table thead tbody "
            "tr td th header footer nav main section article aside canvas svg video audio pre code em strong small blockquote hr "
            "figure figcaption details summary dialog");
        l.constants = words(
            "none auto inherit initial unset revert block inline inline-block flex inline-flex grid inline-grid hidden visible scroll "
            "absolute relative fixed sticky static solid dashed dotted double bold bolder lighter normal italic underline uppercase "
            "lowercase capitalize center left right top bottom middle baseline stretch start end flex-start flex-end space-between "
            "space-around space-evenly row column wrap nowrap pointer default transparent currentColor border-box content-box cover "
            "contain repeat no-repeat ease ease-in ease-out ease-in-out linear infinite both forwards backwards collapse separate");
        l.at_decorators = l.key_colon = true;
        l.selectors = true;
        l.dollar_vars = which == Lang::scss;
        l.capitalized_types = false;
        l.word_chars = "-";
        put(which, l);
    }
    for (const Lang which : {Lang::html, Lang::xml}) {
        auto l = base(which == Lang::html ? "HTML" : "XML", "");
        l.markup = true;
        if (which == Lang::html) l.embedded = embedded;   // <script>, <style>
        put(which, l);
    }
    {
        auto l = base("Ruby", "#", "=begin", "=end", "\"'`");
        l.keywords = words("BEGIN END alias and begin break case class def defined? do else elsif end ensure for if in module next "
                           "not or redo rescue retry return super then undef unless until when while yield");
        l.constants = words("true false nil __FILE__ __LINE__ __method__ __dir__");
        l.specials = words("self require require_relative include extend prepend attr_accessor attr_reader attr_writer private "
                           "protected public raise puts print lambda proc loop new");
        l.at_decorators = l.dollar_vars = l.colon_atoms = l.def_names = true;
        l.word_chars = "?!";
        l.heredocs = 3;
        l.slash_regex = l.percent_literals = true;
        l.interpolation = "#{";
        l.interpolating = "\"";
        put(Lang::ruby, l);
        l.name = "Crystal";
        l.block_open = l.block_close = {};
        for (auto w : words("abstract annotation enum fun lib macro of pointerof sizeof struct typeof uninitialized with")) l.keywords.push_back(w);
        for (auto w : words("getter setter property")) l.specials.push_back(w);
        put(Lang::crystal, l);
    }
    {
        auto l = base("Perl", "#", "", "", "\"'`");
        l.keywords = words("sub my our local use no package require if elsif else unless while until for foreach do last next redo "
                           "return and or not xor eq ne lt gt le ge cmp given when default BEGIN END class method field has");
        l.specials = words("die warn print say shift push pop unshift splice keys values each defined undef scalar ref bless open "
                           "close chomp chop split join map grep sort reverse length substr index sprintf printf exists delete "
                           "wantarray");
        l.at_decorators = l.dollar_vars = l.def_names = true;
        l.pod = true;   // =head1 ... =cut
        l.heredocs = 3;
        l.slash_regex = l.quote_words = true;
        l.interpolation = "${";
        l.interpolating = "\"";
        l.dollar_names = true;
        put(Lang::perl, l);
        l.name = "Raku";
        l.pod = false;
        l.heredocs = 0;   // (its heredoc is q:to/END/)
        l.quote_words = false;
        l.block_open = "=begin";
        l.block_close = "=end";
        for (auto w : words("role grammar token rule regex multi proto only submethod has is does but constant enum subset "
                            "module unit loop repeat gather take react whenever supply emit start await try CATCH"))
            l.keywords.push_back(w);
        for (auto w : words("say put note self")) l.specials.push_back(w);
        l.word_chars = "-";
        put(Lang::raku, l);
    }
    {
        auto l = base("R", "#", "", "", "\"'`");
        l.keywords = words("if else repeat while function for next break in return library require source");
        l.constants = words("TRUE FALSE NULL NA NA_integer_ NA_real_ NA_character_ Inf NaN T F");
        l.capitalized_types = false;
        l.word_chars = ".";
        put(Lang::r, l);
    }
    {
        auto l = base("Julia", "#", "#=", "=#", "\"");
        l.keywords = words("abstract baremodule begin break catch const continue do else elseif end export finally for function "
                           "global if import in isa let local macro module mutable outer primitive public quote return struct try "
                           "type using where while");
        l.constants = words("true false nothing missing Inf NaN pi");
        l.at_decorators = l.triple_quotes = l.colon_atoms = l.char_ticks = l.nested_comments = l.def_names = true;
        l.word_chars = "!";
        l.interpolation = "$(";
        l.interpolating = "\"";
        l.dollar_names = true;
        put(Lang::julia, l);
    }
    {
        auto l = base("Elixir", "#");
        l.keywords = words("after alias and case catch cond def defp defmacro defmacrop defmodule defprotocol defimpl defstruct "
                           "defexception defdelegate defguard defguardp do else end fn for if import in not or quote raise receive "
                           "require rescue try unless unquote use when with");
        l.constants = words("true false nil");
        l.specials = words("__MODULE__ __DIR__ __ENV__ __CALLER__ self");
        l.at_decorators = l.triple_quotes = l.colon_atoms = l.def_names = true;
        l.word_chars = "?!";
        l.sigils = true;
        l.interpolation = "#{";
        l.interpolating = "\"";
        put(Lang::elixir, l);
    }
    {
        auto l = base("Nim", "#", "#[", "]#", "\"");
        l.keywords = words(
            "addr and as asm bind block break case cast concept const continue converter defer discard distinct div do elif else "
            "end enum except export finally for from func if import in include interface is isnot iterator let macro method mixin "
            "mod not notin object of or out proc ptr raise ref return shl shr static template try tuple type using var when while "
            "xor yield");
        l.types = words("int int8 int16 int32 int64 uint uint8 uint16 uint32 uint64 float float32 float64 bool char string cstring "
                        "pointer void auto any untyped typed seq array openArray set range");
        l.constants = words("true false nil");
        l.specials = words("result echo");
        l.triple_quotes = l.char_ticks = l.nested_comments = l.def_names = true;
        put(Lang::nim, l);
    }
    {
        auto l = base("PowerShell", "#", "<#", "#>");
        l.keywords = words("begin break catch class continue data define do dynamicparam else elseif end enum exit filter finally "
                           "for foreach from function hidden if in param process return static switch throw trap try until using "
                           "var while");
        l.types = words("string int bool array hashtable object void double float long byte char datetime psobject pscustomobject");
        l.at_decorators = l.dollar_vars = l.nocase = l.def_names = true;
        l.capitalized_types = false;
        l.word_chars = "-";
        l.interpolation = "$(";
        l.interpolating = "\"";
        l.dollar_names = true;
        put(Lang::powershell, l);
    }
    {
        auto l = base("fish", "#");
        l.keywords = words("and begin break builtin case command continue else end exec for function if in not or return set switch "
                           "test while");
        l.specials = words("echo cd source string math status read printf set_color abbr alias contains count emit eval exit "
                           "functions complete bind argparse");
        l.dollar_vars = l.def_names = true;
        l.capitalized_types = false;
        l.members = false;
        l.juxtaposed = true;   // (set x (math 1 + 2): a command's output, no call)
        l.interpolation = "$(";
        l.interpolating = "\"";
        l.dollar_names = true;
        put(Lang::fish, l);
    }
    {
        auto l = base("Nix", "#", "/*", "*/", "\"");
        l.keywords = words("assert else if in inherit let or rec then with import");
        l.constants = words("true false null");
        l.specials = words("builtins lib pkgs stdenv config self super");
        l.capitalized_types = false;
        l.word_chars = "-'";
        l.string_open = l.string_close = "''";
        l.juxtaposed = true;
        l.interpolation = "${";
        l.interpolating = "\"'";   // (and in a '' string '')
        put(Lang::nix, l);
    }
    {
        auto l = base("Terraform", "#", "/*", "*/", "\"");
        l.keywords = words("resource data variable output locals module provider terraform backend required_providers dynamic for "
                           "in if else endfor endif import moved removed check");
        l.types = words("string number bool list map set object tuple any");
        l.constants = words("true false null");
        l.specials = words("var local each self count path");
        l.capitalized_types = false;
        l.line_comment2 = "//";
        l.interpolation = "${";
        l.interpolating = "\"";
        put(Lang::hcl, l);
    }
    {
        auto l = base("GraphQL", "#", "", "", "\"");
        l.keywords = words("query mutation subscription fragment on type interface union enum input scalar schema extend directive "
                           "implements repeatable");
        l.constants = words("true false null");
        l.at_decorators = l.triple_quotes = l.dollar_vars = l.def_names = l.key_colon = true;
        put(Lang::graphql, l);
    }
    {
        auto l = base("GDScript", "#");
        l.keywords = words("and as assert await break breakpoint class class_name const continue elif else enum extends for func if "
                           "in is match not or pass return signal static super var while yield");
        l.types = words("bool int float void");
        l.constants = words("true false null PI TAU INF NAN");
        l.specials = words("self");
        l.at_decorators = l.triple_quotes = l.dollar_vars = l.def_names = true;
        put(Lang::gdscript, l);
    }
    {
        // (Elm, PureScript, Idris and Agda read as Haskell does, with a few words of their own)
        auto l = base("Haskell", "--", "{-", "-}", "\"");
        l.keywords = words("case class data default deriving do else family forall foreign hiding if import in infix infixl infixr "
                           "instance let module newtype of qualified then type where as pattern mdo proc rec exposing port effect "
                           "ado derive mutual open record postulate");
        l.constants = words("otherwise undefined");
        l.char_ticks = l.nested_comments = true;
        l.word_chars = "'";
        l.juxtaposed = true;
        put(Lang::haskell, l);
    }
    {
        auto l = base("Lean", "--", "/-", "-/", "\"");
        l.keywords = words(
            "abbrev at axiom by calc class def deriving do else end example export extends from fun have if import in inductive "
            "instance lemma let macro match mutual namespace noncomputable notation obtain opaque open partial private protected "
            "section show structure syntax termination_by then theorem universe unsafe variable where with");
        l.constants = words("true false");
        l.char_ticks = l.nested_comments = l.def_names = true;
        l.word_chars = "'";
        l.juxtaposed = true;
        l.interpolation = "{";   // in s!".." and m!".."
        l.string_prefixes = "sm!";
        put(Lang::lean, l);
    }
    {
        auto l = base("Lua", "--", "--[[", "]]");
        l.keywords = words("and break do else elseif end for function goto if in local not or repeat return then until while");
        l.constants = words("true false nil");
        l.specials = words("self _G _ENV require print pairs ipairs type tostring tonumber setmetatable getmetatable select unpack "
                           "pcall error assert next rawget rawset string table math io os coroutine");
        l.def_names = true;
        l.string_open = "[[";
        l.string_close = "]]";
        l.long_brackets = true;   // [==[ ... ]==], --[==[ ... ]==]
        put(Lang::lua, l);
    }
    {
        auto l = base("SQL", "--", "/*", "*/", "\"'`");
        l.keywords = words(
            "add all alter analyze and any as asc begin between by cascade case check column commit constraint create cross "
            "database declare default definer delete desc distinct do drop else elsif end except exception execute exists explain "
            "extension foreign from full function grant group having if ilike in index inner insert intersect into is join key "
            "language lateral left like limit loop materialized natural not offset on only or order outer over owner partition "
            "perform primary procedure raise recursive references rename replace return returning returns revoke right rollback "
            "schema security select sequence set similar table temp temporary then to transaction trigger truncate union unique "
            "update using values view when where while window with");
        l.types = words("int integer bigint smallint tinyint serial bigserial numeric decimal real double precision float boolean "
                        "bool char varchar text date time timestamp timestamptz interval uuid json jsonb bytea blob clob binary "
                        "varbinary money array enum");
        l.constants = words("true false null");
        l.nocase = l.def_names = true;
        l.capitalized_types = false;
        put(Lang::sql, l);
    }
    {
        auto l = base("Ada", "--", "", "", "\"");
        l.keywords = words(
            "abort abs abstract accept access aliased all and array at begin body case constant declare delay delta digits do else "
            "elsif end entry exception exit for function generic goto if in interface is limited loop mod new not null of or "
            "others out overriding package pragma private procedure protected raise range record rem renames requeue return "
            "reverse select separate some subtype synchronized tagged task terminate then type until use when while with xor");
        l.types = words("integer natural positive float boolean character string duration");
        l.constants = words("true false");
        l.nocase = l.char_ticks = l.def_names = true;
        l.capitalized_types = false;
        put(Lang::ada, l);
    }
    {
        auto l = base("Clojure", ";", "", "", "\"");
        l.keywords = words(
            "def defn defn- defmacro defmulti defmethod defprotocol defrecord deftype defonce defstruct ns fn let letfn loop recur "
            "if if-not if-let if-some when when-not when-let when-some when-first cond condp case do doseq dotimes dosync for "
            "while try catch finally throw quote var binding declare require use import refer in-ns new set! and or not some-> "
            "some->> as-> doto reify proxy extend-type extend-protocol comment");
        l.constants = words("true false nil");
        l.colon_atoms = l.paren_heads = l.def_names = true;
        l.word_chars = "-?!*+<>=/.'";
        put(Lang::clojure, l);
    }
    {
        // Scheme, Racket, Common Lisp, Fennel, Janet, Hy
        auto l = base("Lisp", ";", "#|", "|#", "\"");
        l.keywords = words(
            "define define-syntax define-record-type define-values define-struct define-macro define-library lambda let let* letrec "
            "letrec* let-values let*-values let-syntax if cond case when unless do begin set! quote quasiquote unquote and or not "
            "else syntax-rules syntax-case module require provide import export library struct match for for/list for/fold "
            "for/hash for/vector for/and for/or parameterize with-handlers call/cc call-with-current-continuation dynamic-wind "
            "delay force include "
            "defun defmacro defvar defparameter defconstant defclass defmethod defgeneric defstruct defpackage in-package flet "
            "labels macrolet progn prog1 loop dolist dotimes setf setq return-from block handler-case handler-bind unwind-protect "
            "multiple-value-bind destructuring-bind funcall apply declare eval-when "
            "fn local var global set tset each collect icollect accumulate macro macros import-macros");
        l.constants = words("nil t true false");
        l.colon_atoms = l.paren_heads = l.nested_comments = l.def_names = true;
        l.capitalized_types = false;
        l.word_chars = "-?!*+<>=/.:%&~^";
        put(Lang::lisp, l);
    }
    {
        auto l = base("Erlang", "%");
        l.keywords = words("after and andalso band begin bnot bor bsl bsr bxor case catch cond div else end fun if let maybe not of "
                           "or orelse receive rem try when xor");
        l.constants = words("true false undefined ok error");
        put(Lang::erlang, l);
    }
    {
        // (Standard ML reads as OCaml does, with a few words of its own)
        auto l = base("OCaml", "", "(*", "*)", "\"");
        l.keywords = words(
            "and as assert begin class constraint do done downto else end exception external for fun function functor if in include "
            "inherit initializer lazy let match method module mutable new nonrec object of open private rec sig struct then to try "
            "type val virtual when while with "
            "datatype fn handle local raise signature structure andalso orelse abstype case");
        l.types = words("int float bool char string unit list array option bytes exn ref");
        l.constants = words("true false");
        l.char_ticks = l.nested_comments = l.def_names = true;
        l.word_chars = "'";
        l.juxtaposed = true;
        put(Lang::ocaml, l);
    }
    {
        auto l = base("LLVM IR", ";", "", "", "\"");
        l.keywords = words(
            "define declare global constant private internal external linkonce weak appending common available_externally dso_local "
            "unnamed_addr local_unnamed_addr align nounwind readonly readnone noinline optnone uwtable attributes target datalayout "
            "triple source_filename to type opaque nsw nuw exact inbounds tail musttail notail call ret br switch indirectbr invoke "
            "resume unreachable add fadd sub fsub mul fmul udiv sdiv fdiv urem srem frem shl lshr ashr and or xor alloca load store "
            "getelementptr fence cmpxchg atomicrmw trunc zext sext fptrunc fpext fptoui fptosi uitofp sitofp ptrtoint inttoptr "
            "bitcast addrspacecast icmp fcmp phi select va_arg landingpad extractvalue insertvalue extractelement insertelement "
            "shufflevector eq ne ugt uge ult ule sgt sge slt sle oeq ogt oge olt ole one ord ueq une uno");
        l.types = words("void i1 i8 i16 i32 i64 i128 float double half fp128 ptr label metadata x86_fp80 token");
        l.constants = words("true false null undef poison zeroinitializer");
        l.at_decorators = true;
        l.capitalized_types = false;
        l.word_chars = ".";
        put(Lang::llvm, l);
    }
    {
        auto l = base("WebAssembly Text", ";", "(;", ";)", "\"");
        l.keywords = words("module func param result local global table memory elem data start import export type mut block loop if "
                           "then else end br br_if br_table return call call_indirect drop select unreachable nop");
        l.types = words("i32 i64 f32 f64 v128 funcref externref");
        l.dollar_vars = l.nested_comments = true;
        l.capitalized_types = false;
        l.word_chars = ".";
        put(Lang::wat, l);
    }
    {
        auto l = base("Gleam", "//", "", "", "\"");
        l.keywords = words("as assert auto case const delegate derive echo else fn if implement import let macro opaque panic pub "
                           "test todo type use");
        l.constants = words("True False Nil");
        l.at_decorators = l.def_names = true;
        put(Lang::gleam, l);
    }
    {
        auto l = base("TeX", "%", "", "", "");
        l.backslash_names = true;
        l.capitalized_types = false;
        put(Lang::tex, l);
    }
    {
        // prose: a sentence's "in" and "for" are not the language's
        auto l = base("Typst", "//", "/*", "*/", "\"");
        l.at_decorators = l.nested_comments = true;
        l.hash_names = l.equals_headings = true;
        l.capitalized_types = false;
        put(Lang::typst, l);
    }
    {
        auto l = base("Ignore List", "#", "", "", "");
        l.at_decorators = true;   // CODEOWNERS' @team
        l.capitalized_types = false;
        put(Lang::ignore, l);
    }
    return t;
}

[[nodiscard]] const std::array<ed::Language, kLangs>& tables() {
    static const std::array<ed::Language, kLangs> all = build();
    return all;
}

/// The table of a language of the rest: made when the first of its files is read.
[[nodiscard]] ed::Language make_more(const More& m) {
    const Lang like = m.like.empty() ? Lang::plain : lang_named(m.like);
    ed::Language l;
    if (const ed::Language* t = like == Lang::plain ? nullptr : language_of(like)) {
        l = *t;
        l.line_comment = m.line, l.line_comment2 = {}, l.block_open = m.open, l.block_close = m.close;
        l.words = {};
        for (auto w : words(m.words)) l.keywords.push_back(w);   // (Snakemake's, that are not Python's)
    } else if (m.words.empty()) l = general(m.line, m.open, m.close, m.quotes);
    else {
        l = base(m.name, m.line, m.open, m.close, m.quotes);
        l.keywords = words(m.words), l.types = words(m.types);
        l.at_decorators = l.def_names = true;
    }
    l.name = m.name;
    l.nocase = (m.flags & 1) != 0;
    if (l.nocase || (m.flags & 8)) l.capitalized_types = false;
    l.comment_leads = (m.flags & 2) != 0;
    return ed::detail::sorted(std::move(l));
}
[[nodiscard]] const ed::Language& more_table(std::size_t i) {
    static std::array<std::once_flag, kMoreCount> once;
    static std::array<ed::Language, kMoreCount>   all;
    std::call_once(once[i], [&] { all[i] = make_more(kMore[i]); });
    return all[i];
}
[[nodiscard]] constexpr Lang more_lang(std::size_t i) { return static_cast<Lang>(kLangs + i); }

struct Index {
    std::unordered_map<std::string_view, Lang> names, files, endings;
    std::unordered_map<std::string_view, std::string_view> modes;   // kAlso's: a file's ending, or "/Name", and its mode
    std::vector<std::pair<std::string_view, Lang>> begins;
};

[[nodiscard]] const Index& index() {
    static const Index all = [] {
        Index x;
        for (std::size_t i = 0; i < kMoreCount; ++i) {   // (words of its own go before a comment's)
            if (!(kMore[i].flags & 4)) continue;
            x.names.try_emplace(kMore[i].id, more_lang(i));
            for (auto f : words(kMore[i].files)) (f.starts_with('/') ? x.files.try_emplace(f.substr(1), more_lang(i)) : x.endings.try_emplace(f, more_lang(i)));
        }
        for (const Row& r : kRows) {
            for (auto n : words(r.names)) x.names.try_emplace(n, r.lang);
            for (auto f : words(r.files)) {
                if (!f.starts_with('/')) x.endings.try_emplace(f, r.lang);
                else if (f.ends_with('*')) x.begins.emplace_back(f.substr(1, f.size() - 2), r.lang);
                else x.files.try_emplace(f.substr(1), r.lang);
            }
        }
        for (std::size_t i = 0; i < kMoreCount; ++i) {
            x.names.try_emplace(kMore[i].id, more_lang(i));
            for (auto f : words(kMore[i].files)) {
                if (f.starts_with('/')) x.files.try_emplace(f.substr(1), more_lang(i));
                else x.endings.try_emplace(f, more_lang(i));
            }
        }
        for (const Also& a : kAlso)
            for (auto f : words(a.files)) x.modes.try_emplace(f, a.mode);
        return x;
    }();
    return all;
}

[[nodiscard]] std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c;
    return out;
}

}  // namespace

const ed::Language* language_of(Lang l) {
    const auto i = static_cast<std::size_t>(l);
    if (i >= kLangs + kMoreCount) return nullptr;
    if (i >= kLangs) return &more_table(i - kLangs);
    const ed::Language& t = tables()[i];
    return t.name.empty() ? nullptr : &t;
}

Lang lang_for(std::string_view name) noexcept {
    const Index& x = index();
    const auto slash = name.rfind('/');
    const std::string_view base = slash == std::string_view::npos ? name : name.substr(slash + 1);
    if (const auto it = x.files.find(base); it != x.files.end()) return it->second;
    for (const auto& [begin, lang] : x.begins)
        if (base.starts_with(begin)) return lang;
    const auto dot = base.rfind('.');
    if (dot == std::string_view::npos) return Lang::plain;
    const std::string_view ext = base.substr(dot + 1);
    if (const auto it = x.endings.find(ext); it != x.endings.end()) return it->second;
    const std::string low = lower(ext);   // README.MD, MAIN.CPP
    if (const auto it = x.endings.find(low); it != x.endings.end()) return it->second;
    for (auto at = base.find('.'); at < dot; at = base.find('.', at + 1))   // x.haml.deface
        if (const auto it = x.endings.find(base.substr(at + 1)); it != x.endings.end()) return it->second;
    return Lang::plain;
}

Lang lang_named(std::string_view name) noexcept {
    const std::string low = lower(name);
    const Index& x = index();
    if (const auto it = x.names.find(low); it != x.names.end()) return it->second;
    if (const auto it = x.endings.find(low); it != x.endings.end()) return it->second;   // ```kt, ```rb
    return Lang::plain;
}

std::string_view mode_of_file(std::string_view name) {
    const auto& modes = index().modes;
    const std::string at(name.substr(name.rfind('/') + 1));
    if (const auto it = modes.find("/" + at); it != modes.end()) return it->second;
    for (std::size_t dot = at.find('.'); dot != std::string::npos; dot = at.find('.', dot + 1)) {   // x.erb.deface, then x.deface
        const std::string ext = at.substr(dot + 1);
        for (const std::string& e : {ext, lower(ext)})
            if (const auto it = modes.find(e); it != modes.end()) return it->second;
    }
    return {};
}

std::optional<LanguageFacts> facts_of(Lang l) {
    const auto i = static_cast<std::size_t>(l);
    if (i < kLangs || i >= kLangs + kMoreCount) return std::nullopt;
    const More& m = kMore[i - kLangs];
    return LanguageFacts{m.name, m.id, m.line, m.open, m.close};
}
std::optional<LanguageFacts> facts_named(std::string_view name) {
    Lang l = lang_named(name);
    if (l == Lang::plain) return std::nullopt;
    if (auto rest = facts_of(l)) return rest;
    if (l == Lang::markdown) return LanguageFacts{"Markdown", "markdown", "", "<!--", "-->"};
    const std::string_view id = lang_id(l);
    if (l == Lang::elisp) l = Lang::lisp;
    const ed::Language* t = language_of(l);
    if (!t) return std::nullopt;
    return LanguageFacts{t->name, id, t->line_comment, t->block_open, t->block_close};
}
std::vector<LanguageFacts> more_languages() {
    std::vector<LanguageFacts> out;
    for (std::size_t i = 0; i < kMoreCount; ++i)
        if (!(kMore[i].flags & 4)) out.push_back(*facts_of(more_lang(i)));
    return out;
}

std::string_view lang_id(Lang l) noexcept {
    if (const auto i = static_cast<std::size_t>(l); i >= kLangs && i < kLangs + kMoreCount) return kMore[i - kLangs].id;
    for (const Row& r : kRows)
        if (r.lang == l) return r.names.substr(0, r.names.find(' '));
    return {};
}

std::vector<std::string_view> language_words(std::string_view file) {
    std::vector<std::string_view> out;
    Lang l = lang_for(file);
    if (l == Lang::plain) l = lang_named(file);
    switch (l) {
    case Lang::plain: case Lang::elisp: case Lang::markdown: case Lang::json: case Lang::config:
    case Lang::code_slash: case Lang::code_hash: case Lang::code_dash: case Lang::code_semi: case Lang::code_percent:
    case Lang::css: case Lang::scss:   // (its words are what a property is set to: no use where a property is typed)
        break;
    default:
        if (const ed::Language* t = language_of(l))
            for (const auto* list : {&t->keywords, &t->types, &t->constants, &t->specials})
                out.insert(out.end(), list->begin(), list->end());
    }
    return out;
}

}  // namespace eemacs::core
