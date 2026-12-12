#ifndef RE_[-cmake_project_name-]_DEVICE_H
#define RE_[-cmake_project_name-]_DEVICE_H

#include <logging.h>
#include <JukeboxTypes.h>

class Device
{
public:
  //! Number of frames rendered by each call to renderBatch
  static constexpr int kBatchSize = 64;

  //! Constructor for when you don't care about sample rate
  Device() : fSampleRate{-1}
  {
    DLOG_F(INFO, "Device()");
    initProperties();
  }

  //! Constructor with sample rate
  explicit Device(int iSampleRate) : fSampleRate{iSampleRate}
  {
    DLOG_F(INFO, "Device(%d)", iSampleRate);
    initProperties();
  }

  inline int getSampleRate() const { return fSampleRate; }

  void renderBatch(const TJBox_PropertyDiff *iPropertyDiffs, TJBox_UInt32 iDiffCount);

private:
  //! Looks up the properties and jacks of motherboard_def.lua (once: not in every batch)
  void initProperties();
  //! Property changes and notes (those listed in rt_input_setup in realtime_controller.lua)
  void handleDiffs(const TJBox_PropertyDiff *iPropertyDiffs, TJBox_UInt32 iDiffCount);
  //! Reads the input jacks into mAudio and mCV
  void readInputs();
  //! Fills the output jacks in mAudio and mCV
  void process();
  //! Writes mAudio and mCV to the output jacks
  void writeOutputs();
[-device-methods-]
protected:
  int fSampleRate;

  // Properties and jacks in the motherboard
[-device-members-]
[-device-state-]};

#endif //RE_[-cmake_project_name-]_DEVICE_H
