#ifndef RE_[-cmake_project_name-]_DEVICE_H
#define RE_[-cmake_project_name-]_DEVICE_H

#include <logging.h>
#include <JukeboxTypes.h>

class Device
{
public:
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
  //! Looks up the properties and sockets added with RE Create
  void initProperties();

protected:
  int fSampleRate;

  // Properties and sockets added with RE Create
[-device-members-]
};

#endif //RE_[-cmake_project_name-]_DEVICE_H
