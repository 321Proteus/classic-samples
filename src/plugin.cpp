// A small effect. What matters is the framework it pulls in: an editor with
// many kinds of widgets, files, XML, audio formats and DSP.

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

namespace sample {

struct Voice : juce::SynthesiserVoice {
	bool canPlaySound(juce::SynthesiserSound*) override { return true; }
	void startNote(int note, float velocity, juce::SynthesiserSound*,
		int) override {
		oscillator.setFrequency(
			float(juce::MidiMessage::getMidiNoteInHertz(note)));
		level = velocity;
	}
	void stopNote(float, bool) override { clearCurrentNote(); }
	void pitchWheelMoved(int) override {}
	void controllerMoved(int, int) override {}
	void renderNextBlock(
		juce::AudioBuffer<float>& buffer, int start, int count) override {
		for (int i = 0; i < count; i++)
			for (int c = 0; c < buffer.getNumChannels(); c++)
				buffer.addSample(
					c, start + i, oscillator.processSample(0.0f) * level);
	}

	juce::dsp::Oscillator<float> oscillator{ [](float x) {
		return std::sin(x);
	} };
	float level = 0;
};

struct Sound : juce::SynthesiserSound {
	bool appliesToNote(int) override { return true; }
	bool appliesToChannel(int) override { return true; }
};

struct Presets : juce::TableListBoxModel {
	int getNumRows() override { return names.size(); }
	void paintRowBackground(
		juce::Graphics& g, int, int, int, bool selected) override {
		if (selected) g.fillAll(juce::Colours::lightblue);
	}
	void paintCell(juce::Graphics& g, int row, int, int width, int height,
		bool) override {
		g.drawText(names[row], 0, 0, width, height,
			juce::Justification::centredLeft);
	}
	juce::StringArray names{ "Init", "Warm", "Bright" };
};

struct Node : juce::TreeViewItem {
	explicit Node(juce::File f) : file(std::move(f)) {}
	bool mightContainSubItems() override { return file.isDirectory(); }
	void itemOpennessChanged(bool open) override {
		if (open && getNumSubItems() == 0)
			for (const auto& f :
				file.findChildFiles(juce::File::findFilesAndDirectories, false))
				addSubItem(new Node(f));
	}
	juce::File file;
};

class Processor : public juce::AudioProcessor {
public:
	Processor()
		: AudioProcessor(BusesProperties()
				  .withInput("In", juce::AudioChannelSet::stereo())
				  .withOutput("Out", juce::AudioChannelSet::stereo())),
		  state(*this, &undo, "state", layout()) {
		for (int i = 0; i < 4; i++)
			synth.addVoice(new Voice);
		synth.addSound(new Sound);
		formats.registerBasicFormats();
	}

	static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
		using namespace juce;
		return { std::make_unique<AudioParameterFloat>(
					 ParameterID{ "cutoff", 1 }, "Cutoff",
					 NormalisableRange<float>(20.0f, 20000.0f), 1000.0f),
			std::make_unique<AudioParameterChoice>(ParameterID{ "mode", 1 },
				"Mode", StringArray{ "Low", "High" }, 0),
			std::make_unique<AudioParameterBool>(
				ParameterID{ "bypass", 1 }, "Bypass", false) };
	}

	const juce::String getName() const override { return "Classic Sample"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	double getTailLengthSeconds() const override { return 0; }
	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return {}; }
	void changeProgramName(int, const juce::String&) override {}
	bool hasEditor() const override { return true; }
	juce::AudioProcessorEditor* createEditor() override;

	void prepareToPlay(double rate, int block) override {
		const juce::dsp::ProcessSpec spec{ rate, juce::uint32(block), 2 };
		synth.setCurrentPlaybackSampleRate(rate);
		chain.prepare(spec);
		convolution.prepare(spec);
	}
	void releaseResources() override {}

	void processBlock(
		juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
		synth.renderNextBlock(buffer, midi, 0, buffer.getNumSamples());
		juce::dsp::AudioBlock<float> block(buffer);
		juce::dsp::ProcessContextReplacing<float> context(block);
		chain.get<0>().setCutoffFrequency(
			state.getRawParameterValue("cutoff")->load());
		chain.process(context);
		convolution.process(context);
	}

	void getStateInformation(juce::MemoryBlock& out) override {
		if (const auto xml = state.copyState().createXml())
			copyXmlToBinary(*xml, out);
	}
	void setStateInformation(const void* data, int size) override {
		if (const auto xml = getXmlFromBinary(data, size))
			state.replaceState(juce::ValueTree::fromXml(*xml));
	}

	juce::UndoManager undo;
	juce::AudioProcessorValueTreeState state;
	juce::AudioFormatManager formats;
	juce::Synthesiser synth;
	juce::dsp::ProcessorChain<juce::dsp::StateVariableTPTFilter<float>,
		juce::dsp::Reverb, juce::dsp::Compressor<float>>
		chain;
	juce::dsp::Convolution convolution;
};

class Editor : public juce::AudioProcessorEditor,
			   private juce::Timer,
			   private juce::Button::Listener {
public:
	explicit Editor(Processor& p)
		: AudioProcessorEditor(p), processor_(p),
		  attachment_(p.state, "cutoff", cutoff_),
		  thumbnail_(512, p.formats, cache_) {
		table_.setModel(&presets_);
		table_.getHeader().addColumn("Name", 1, 120);
		tree_.setRootItem(&root_);
		load_.addListener(this);
		tabs_.addTab("Presets", juce::Colours::white, &table_, false);
		tabs_.addTab("Files", juce::Colours::white, &tree_, false);
		tabs_.addTab("Code", juce::Colours::white, &code_, false);
		tabs_.addTab("Colour", juce::Colours::white, &colour_, false);
		for (auto* c : std::initializer_list<juce::Component*>{
				 &cutoff_, &load_, &tabs_, &keyboard_, &text_ })
			addAndMakeVisible(c);
		setLookAndFeel(&look_);
		setSize(640, 480);
		startTimerHz(30);
	}
	~Editor() override {
		setLookAndFeel(nullptr);
		tree_.setRootItem(nullptr);
	}

	void paint(juce::Graphics& g) override {
		g.fillAll(juce::Colours::darkgrey);
		thumbnail_.drawChannels(g, getLocalBounds().removeFromBottom(60), 0,
			thumbnail_.getTotalLength(), 1.0f);
	}

	void resized() override {
		auto area = getLocalBounds();
		area.removeFromBottom(60);
		keyboard_.setBounds(area.removeFromBottom(60));
		cutoff_.setBounds(area.removeFromTop(40));
		load_.setBounds(area.removeFromTop(30));
		text_.setBounds(area.removeFromTop(30));
		tabs_.setBounds(area);
	}

private:
	void timerCallback() override { repaint(); }

	void buttonClicked(juce::Button*) override {
		chooser_ = std::make_unique<juce::FileChooser>("Open a sound");
		chooser_->launchAsync(juce::FileBrowserComponent::openMode,
			[this](const juce::FileChooser& c) {
				thumbnail_.setSource(new juce::FileInputSource(c.getResult()));
			});
	}

	Processor& processor_;
	juce::LookAndFeel_V4 look_;
	juce::Slider cutoff_;
	juce::AudioProcessorValueTreeState::SliderAttachment attachment_;
	juce::TextButton load_{ "Load" };
	juce::TextEditor text_;
	Presets presets_;
	juce::TableListBox table_;
	Node root_{ juce::File::getSpecialLocation(
		juce::File::userMusicDirectory) };
	juce::TreeView tree_;
	juce::CodeDocument document_;
	juce::CPlusPlusCodeTokeniser tokeniser_;
	juce::CodeEditorComponent code_{ document_, &tokeniser_ };
	juce::ColourSelector colour_;
	juce::TabbedComponent tabs_{ juce::TabbedButtonBar::TabsAtTop };
	juce::MidiKeyboardState keys_;
	juce::MidiKeyboardComponent keyboard_{ keys_,
		juce::MidiKeyboardComponent::horizontalKeyboard };
	juce::AudioThumbnailCache cache_{ 1 };
	juce::AudioThumbnail thumbnail_;
	std::unique_ptr<juce::FileChooser> chooser_;
};

juce::AudioProcessorEditor* Processor::createEditor() {
	return new Editor(*this);
}

} // namespace sample

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
	return new sample::Processor;
}
