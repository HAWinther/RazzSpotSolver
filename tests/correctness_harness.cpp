// Test-only access to the production numerical implementation, never an oracle.
#include "rank_fifth.h"
using namespace razz;
int main(int argc,char**argv){
    try {
        require(argc==2,"request required");
        std::ifstream file(argv[1]); json request; file>>request;
        RankFifthSolver solver(request.at("spot"),"dcfr",1024);
        solver.set_threads(2); solver.set_update_mode("parallel_cached",1024);
        for(int i=0;i<request.value("iterations",0);++i)solver.iteration();
        std::string profile=request.value("profile",std::string());
        if(!profile.empty())solver.played_policy=[&](const RankFifthSolver::Block&b){
            auto&t=solver.node(b.context,b.node);size_t n=t.actions.size();
            std::vector<double> pi(b.n*n);
            std::string chosen="check";
            if(profile=="check_call")chosen=t.actions[0]=="check"?"check":"call";
            else if(profile=="raise_call")chosen=std::find(t.actions.begin(),t.actions.end(),"raise")!=t.actions.end()?"raise":t.actions[0]=="check"?"bet":"call";
            else throw std::runtime_error("unknown profile");
            auto a=std::find(t.actions.begin(),t.actions.end(),chosen)-t.actions.begin();
            for(size_t h=0;h<b.n;++h)pi[h*n+a]=1;
            return pi;
        };
        json trees=json::array();
        for(auto&tree:solver.trees){json nodes=json::array();for(auto&t:tree)nodes.push_back({{"street",t.street},{"actor",t.actor},{"terminal",t.terminal},{"folded",t.folded},{"paid",t.paid},{"history",t.history},{"actions",t.actions},{"children",t.children}});trees.push_back(nodes);}
        std::cout<<json({{"quality",solver.quality()},{"strategy",solver.strategy()},{"trees",trees}}).dump()<<std::endl;
    } catch(const std::exception&e){std::cerr<<e.what()<<std::endl;return 1;}
}
