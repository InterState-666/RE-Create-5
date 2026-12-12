#include "Device.h"
#include <Jukebox.h>

[-device-helpers-]//------------------------------------------------------------------------
// Device::initProperties
//------------------------------------------------------------------------
void Device::initProperties()
{
[-device-init-]
}

//------------------------------------------------------------------------
// Device::renderBatch
//------------------------------------------------------------------------
void Device::renderBatch(const TJBox_PropertyDiff *iPropertyDiffs, TJBox_UInt32 iDiffCount)
{
  handleDiffs(iPropertyDiffs, iDiffCount);
  readInputs();
  process();
  writeOutputs();
}

//------------------------------------------------------------------------
// Device::handleDiffs
//------------------------------------------------------------------------
void Device::handleDiffs(const TJBox_PropertyDiff *iPropertyDiffs, TJBox_UInt32 iDiffCount)
{
[-device-render-]
}

//------------------------------------------------------------------------
// Device::readInputs
//------------------------------------------------------------------------
void Device::readInputs()
{
[-device-read-]
}

//------------------------------------------------------------------------
// Device::process
//------------------------------------------------------------------------
void Device::process()
{
[-device-process-]
}

//------------------------------------------------------------------------
// Device::writeOutputs
//------------------------------------------------------------------------
void Device::writeOutputs()
{
[-device-write-]
}
[-device-definitions-]
