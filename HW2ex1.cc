#include <errno.h>
#include <signal.h>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <queue>
#include "hcm.h"
#include "flat.h"
#include "hcmvcd.h"
#include "hcmsigvec.h"

using namespace std;

//globals:
bool verbose = false;
set< string> globalNodes;
const string inNode = "inNode";
const string outNode = "outNode";
const string signalVal = "sigval";
const int OUT_PORT = 2;
const int IN_PORT = 1;
const string DFF = "dff";
const string clk = "CLK";
const string din = "D";
const string previous_res ="prev_res";
const string prev_val = "prev_val";

/*
	initEventQueue:
		- init signals in all nodes
		Node:
			sigval int
	pushNextGates:
		Instance:
			inNode hcmNode*
			outNode hcmNode*

*/

queue<hcmNode*> eventQueue;
queue<hcmInstance*> gateQueue;
void event_processor();
void gate_processor(bool first);
void dff_update (hcmCell* flatcell);

void initEventQueue(hcmCell *flatCell, map<string, pair<hcmNodeCtx*, hcmNode*>>& inputNodes, 
				map<string, pair<hcmNodeCtx*, hcmNode*>>& outputNodes, 
				map<string, pair<hcmNodeCtx*, hcmNode*>>& vcdMap) {
	auto nodes = flatCell->getNodes();
	list<const hcmInstance*> parents;

	for(auto node : nodes) {
		node.second->setProp(signalVal, false);


		if(node.second->getPort()) {
			auto ctx = new hcmNodeCtx(parents, node.second);
			vcdMap[node.second->getName()].first = ctx;
			vcdMap[node.second->getName()].second = node.second;

			if(node.second->getPort()->getDirection() == OUT_PORT) {
				outputNodes[node.second->getName()].first = ctx;
				outputNodes[node.second->getName()].second = node.second;
			} else {
				inputNodes[node.second->getName()].first = ctx;
				inputNodes[node.second->getName()].second = node.second;
				node.second->setProp(prev_val, false);
			}
		}	
	}

	for(auto nodeItem : flatCell->getNodes()) {
		auto currNode = nodeItem.second;

		if((!currNode->getPort() || currNode->getPort()->getDirection() == IN_PORT) && globalNodes.find(currNode->getName()) == globalNodes.end()) {
			eventQueue.push(currNode);
		}
	}

			
		
}


void initGateQueue(hcmCell* flatCell) {
	auto insts = flatCell->getInstances();
	hcmInstPort* currInstPort;

	for(auto inst : insts) {
		auto currInst = inst.second;
		hcmCell* master = currInst->masterCell();
		string cellName;
		if(master) {
			cellName = master->getName();
		}
		if(cellName == DFF){
			currInst->setProp(previous_res,false);
		}
		for(auto instPort : inst.second->getInstPorts()) {
			currInstPort = instPort.second;
			
			if(currInstPort->getPort()->getDirection() == OUT_PORT) {
				inst.second->setProp(outNode, currInstPort->getNode());
			}
			

			if(cellName == DFF && currInstPort->getPort()->getDirection() == IN_PORT) {
				currInst->setProp(currInstPort->getPort()->getName(), currInstPort->getNode());
			}
		}
	}
}

void pushNextGates(hcmNode* node) {
	hcmInstPort* currInstPort;
	
	for(auto instPort : node->getInstPorts()) {
		currInstPort = instPort.second;
		if(currInstPort->getPort()->getDirection() == IN_PORT) {
			currInstPort->getInst()->setProp(inNode, node);
			gateQueue.push(currInstPort->getInst());
		}
	}
}




int main(int argc, char **argv) {
	int argIdx = 1;
	int anyErr = 0;
	unsigned int i;
	vector<string> vlgFiles;
	
	if (argc < 5) {
		anyErr++;
	} 
	else {
		if (!strcmp(argv[argIdx], "-v")) {
			argIdx++;
			verbose = true;
		}
		for (;argIdx < argc; argIdx++) {
			vlgFiles.push_back(argv[argIdx]);
		}
		
		if (vlgFiles.size() < 2) {
			cerr << "-E- At least top-level and single verilog file required for spec model" << endl;
			anyErr++;
		}
	}

	if (anyErr) {
		cerr << "Usage: " << argv[0] << "  [-v] top-cell signal_file.sig.txt vector_file.vec.txt file1.v [file2.v] ... \n";
		exit(1);
	}
 
	
	globalNodes.insert("VDD");
	globalNodes.insert("VSS");
	
	hcmDesign* design = new hcmDesign("design");
	string cellName = vlgFiles[0];
	for (i = 3; i < vlgFiles.size(); i++) {
		printf("-I- Parsing verilog %s ...\n", vlgFiles[i].c_str());
		if (!design->parseStructuralVerilog(vlgFiles[i].c_str())) {
			cerr << "-E- Could not parse: " << vlgFiles[i] << " aborting." << endl;
			exit(1);
		}
	}

	hcmCell *topCell = design->getCell(cellName);
	if (!topCell) {
		printf("-E- could not find cell %s\n", cellName.c_str());
		exit(1);
	}
	hcmNode* node;
	
	hcmCell *flatCell = hcmFlatten(cellName + string("_flat"), topCell, globalNodes);
	cout << "-I- Top cell flattened" << endl;

	string signalTextFile = vlgFiles[1];
	string vectorTextFile = vlgFiles[2];

	
	// Genarate the vcd file
	//-----------------------------------------------------------------------------------------//
	// If you need to debug internal nodes, set debug_mode to true in order to see in 
	// the vcd file and waves the internal nodes.
	// NOTICE !!!
	// you need to submit your work with debug_mode = false
	// vcdFormatter vcd(cellName + ".vcd", flatCell, globalNodes, true);  <--- for debug only!
	//-----------------------------------------------------------------------------------------//
	vcdFormatter vcd(cellName + ".vcd", flatCell, globalNodes);
	if(!vcd.good()) {
		
		exit(1);
	}
	
	// initiate the time variable "time" to 1 
	int time = 1;
	hcmSigVec parser(signalTextFile, vectorTextFile, verbose);
	set<string> signals;
	
	parser.getSignals(signals);

	//-----------------------------------------------------------------------------------------//
	//enter your code below
	map<string, pair<hcmNodeCtx*, hcmNode*>> inputNodes;
	map<string, pair<hcmNodeCtx*, hcmNode*>> outputNodes;
	map<string, pair<hcmNodeCtx*, hcmNode*>> vcdMap;

	initEventQueue(flatCell, inputNodes, outputNodes, vcdMap);
	initGateQueue(flatCell);

	
	list<const hcmInstance *> parents;

	bool firstIteration = true;

	while (parser.readVector() == 0) {
		for(auto sigName : signals) {
			bool value = false;
			parser.getSigValue(sigName, value);
			inputNodes[sigName].second->setProp(signalVal,value);

			bool prevVal = false;
			inputNodes[sigName].second->getProp(prev_val, prevVal);
			if(prevVal != value || firstIteration) {
				eventQueue.push(inputNodes[sigName].second);
				inputNodes[sigName].second->setProp(prev_val, value);
			}
			
		}

		dff_update (flatCell);


		while(!eventQueue.empty()) {
			event_processor();
			
			gate_processor(firstIteration);
		}

		firstIteration = false;

		for(auto vcdItem : vcdMap) {
			auto node = vcdItem.second.second;
			auto ctx = vcdItem.second.first;
			bool value;
			node->getProp(signalVal, value);
			vcd.changeValue(ctx, value);
		}

		// go over all values and write them to the vcd.
		
		vcd.changeTime(time++);
	}

	//-----------------------------------------------------------------------------------------//
}	

void event_processor() {
	while (! eventQueue.empty()){
		hcmNode* curr_node = eventQueue.front();
		eventQueue.pop();
		pushNextGates(curr_node);
	}

}


bool orFunc(bool in1, bool in2) {
	return in1 || in2;
}

bool andFunc(bool in1, bool in2) {
	return in1 && in2;
}

bool xorFunc(bool in1, bool in2) {
	return in1 != in2;
}

bool compare_inputs(hcmInstance* inst, bool (*f) (bool, bool)) {
	vector<bool> values;
	bool value;
	for(auto instPort : inst->getInstPorts()) {
		if(instPort.second->getPort()->getDirection() == IN_PORT) {
			instPort.second->getNode()->getProp(signalVal, value);
			values.push_back(value);
		}
	}

	bool lastVal = values[0];
	for(int i=1; i<values.size(); i++) {
		lastVal = f(lastVal, values[i]);
	}

	return lastVal;
}

void gate_processor(bool first) {
	while (!gateQueue.empty()){
		hcmInstance* curr_gate = gateQueue.front();
		gateQueue.pop();

		hcmCell* master = curr_gate->masterCell();

		if(master){
			string cellname = master->getName();

			string gateType;
            for (char c : cellname) {
                if (std::isalpha(c)) {
                    gateType += c;
				}

            }
			

			hcmNode* in_Node;
			hcmNode* out_Node;
			bool result;
			bool prev_result;
			bool processed_val;
			curr_gate->getProp(inNode,in_Node);
			
			curr_gate->getProp(outNode,out_Node);

			
			
			in_Node->getProp(signalVal,processed_val);
			
			out_Node->getProp(signalVal,result);
			
			out_Node->getProp(signalVal,prev_result);
				
			 if (gateType == "inv" || gateType == "not") {
                // Process NOT gate
				result = !processed_val;
				out_Node->setProp(signalVal,!processed_val);

            } else if (gateType == "or") {
                // Process OR gate
				result = compare_inputs(curr_gate, orFunc);
				out_Node->setProp(signalVal, result);
            } else if (gateType == "and") {
                // Process AND gate
				result = compare_inputs(curr_gate, andFunc);
				out_Node->setProp(signalVal, result);

            } else if (gateType == "xor") {
                // Process XOR gate
				result = compare_inputs(curr_gate, xorFunc);
				out_Node->setProp(signalVal, result);
            } else if (gateType == "nand") {
                // Process NAND gate
				result = !compare_inputs(curr_gate, andFunc);
				out_Node->setProp(signalVal, result);

            } else if (gateType == "nor") {
                // Process NOR gate
				result = !compare_inputs(curr_gate, orFunc);
				out_Node->setProp(signalVal, result);

            } else if (gateType == "xnor") {
                // Process XNOR gate
				result = !compare_inputs(curr_gate, xorFunc);
				out_Node->setProp(signalVal, result);

			} else if (gateType == "buffer"){	
				result = processed_val;
				out_Node->setProp(signalVal,processed_val);	
			} else if (gateType == "dff") {
                continue;
            } else {
                // Handle unknown gate type
				out_Node->setProp(signalVal,result );
            }
			

			if(result != prev_result){
				eventQueue.push(out_Node);
			}
		}
	}
}


void dff_update (hcmCell* flatcell){
	
	for(const auto instance : flatcell->getInstances()){
		if(instance.second->masterCell()->getName() == "dff"){
			// Process dff gate
				hcmNode* clock;
				hcmNode* data;
				hcmNode* out_Node;
				bool clk_val;
				bool data_val;
				bool result;
				bool prev_result;

				instance.second-> getProp(outNode,out_Node);
				instance.second-> getProp(clk,clock);
				
				instance.second-> getProp(din,data);
				out_Node->getProp(signalVal,result);
				out_Node->getProp(signalVal,prev_result);


				clock->getProp(signalVal,clk_val);
				
				data->getProp(signalVal,data_val);
				instance.second->setProp("prev_res",result);
				

				if(clk_val){
					out_Node->setProp(signalVal,data_val);
					result = data_val;
				}	
				else{
					out_Node->setProp(signalVal,result);
				}
		
				if (result != prev_result){
	
					eventQueue.push(out_Node);
				}

		}
	}
}